// SKSE プラグイン(Data\SKSE\Plugins の DLL)の読み込みと、プラグインに渡す機能。
//
// 手順は SKSE の PluginManager と同じ:
//   1. フォルダの *.dll を順に LoadLibrary する。
//   2. 1.5.97: SKSEPlugin_Query → SKSEPlugin_Load を呼ぶ。1.6 以降: SKSEPlugin_Version(データ)を確かめて SKSEPlugin_Load を呼ぶ。
//   3. 全部終わったら、kPostLoad、kPostPostLoad のメッセージを送る。
// 構造体の配置は third_party\CommonLibSSE-NG-MIT\include\SKSE\Impl\Stubs.h(SKSE の PluginAPI.h と同じ)。
#include "plugin_host.h"

#include "plugin_win.h"
#include "serialization.h"
#include "../mainthread.h"
#include "../events/events.h"

#include "RE/Skyrim.h"
#include "SKSE/Events.h"
#include "SKSE/Impl/Stubs.h"
#include "SKSE/Trampoline.h"

#include <atomic>
#include <cstring>
#include <deque>
#include <mutex>
#include <set>
#include <vector>

namespace skyshim::plugins
{
	namespace
	{
		using namespace SKSE::detail;
		using SKSE::PluginHandle;

		constexpr PluginHandle kInvalidHandle = static_cast<PluginHandle>(-1);

		// プラグインに知らせる SKSE の版(SKSE の形式で詰めた値)。その版のゲーム用の、最後の SKSE64 に合わせる。
#if defined(SKYRIM_SUPPORT_AE)
		constexpr std::uint32_t kSkseVersion = 0x02020060;  // 2.2.6
#else
		constexpr std::uint32_t kSkseVersion = 0x02000140;  // 2.0.20
#endif
		constexpr std::uint32_t kReleaseIndex = 75;  // Papyrus の SKSE.GetVersionRelease と同じ値

		// QueryInterface の番号(SKSE の kInterface_*)。
		enum : std::uint32_t { kScaleform = 1, kPapyrus, kSerialization, kTask, kMessaging, kObject, kTrampoline };

		struct Plugin
		{
			void*       module = nullptr;
			std::string file;
			PluginInfo  info{};
		};

		// SKSEMessagingInterface::Message と同じ配置。
		struct MessageData
		{
			const char*   sender;
			std::uint32_t type;
			std::uint32_t dataLen;
			void*         data;
		};
		using MessageCallback = void (*)(MessageData*);

		struct Listener
		{
			PluginHandle    listener;
			MessageCallback callback;
		};

		using ScaleformCallback = bool (*)(RE::GFxMovieView*, RE::GFxValue*);
		using PapyrusCallback = bool (*)(RE::BSScript::IVirtualMachine*);

		struct ScaleformPlugin
		{
			std::string       name;
			ScaleformCallback callback;
		};

		LogFn                              g_log = nullptr;
		std::recursive_mutex               g_mutex;
		std::deque<Plugin>                 g_plugins;   // ハンドル = 添字 + 1(0 は SKSE 自身)
		PluginHandle                       g_current = 0;
		bool                               g_loading = false;
		std::vector<std::vector<Listener>> g_listeners;  // 添字 = 送り元のハンドル
		std::vector<ScaleformPlugin>       g_scaleform;
		std::vector<PapyrusCallback>       g_papyrus;
		RE::BSScript::IVirtualMachine*     g_vm = nullptr;
		std::set<std::string>              g_notes;
		std::vector<void (*)(Message)>     g_internal;  // Skyshim の中の受け口(取り込んだ Engine Fixes など)
		std::vector<std::pair<std::wstring, std::string>> g_skipped;  // 読み込まない DLL のファイル名と、その理由

		void Log(const char* a_fmt, auto... a_args)
		{
			if (g_log) g_log(a_fmt, a_args...);
		}

		const char* NameOf(PluginHandle a_handle)
		{
			if (a_handle == 0) return "SKSE";
			if (a_handle <= g_plugins.size()) return g_plugins[a_handle - 1].info.name;
			return nullptr;
		}

		// 未実装の機能が使われたことを、機能とプラグインの組ごとに 1 回だけ記録する。
		void NoteOnce(const char* a_what, PluginHandle a_handle)
		{
			std::lock_guard l(g_mutex);
			const char*     name = NameOf(a_handle);
			std::string     key = std::string(a_what) + "|" + std::to_string(a_handle);
			if (!g_notes.insert(key).second) return;
			Log("PLUGIN_API_NOT_IMPLEMENTED %s (plugin handle=%u %s)", a_what, a_handle, name ? name : "(loading)");
		}

		PluginHandle Lookup(const char* a_name)
		{
			if (!a_name) return kInvalidHandle;
			if (_stricmp(a_name, "SKSE") == 0) return 0;
			for (std::size_t i = 0; i < g_plugins.size(); ++i)
				if (g_plugins[i].info.name && _stricmp(g_plugins[i].info.name, a_name) == 0) return static_cast<PluginHandle>(i + 1);
			return kInvalidHandle;
		}

		// ---- Scaleform ----
		bool Scaleform_Register(const char* a_name, void* a_callback)
		{
			if (!a_name || !a_callback) return false;
			std::lock_guard l(g_mutex);
			g_scaleform.push_back({ a_name, reinterpret_cast<ScaleformCallback>(a_callback) });
			return true;
		}

		void Scaleform_RegisterForInventory(void*)
		{
			NoteOnce("Scaleform.RegisterForInventory (callback is never called)", g_current);
		}

		// ---- Papyrus ----
		bool Papyrus_Register(void* a_callback)
		{
			if (!a_callback) return false;
			RE::BSScript::IVirtualMachine* vm = nullptr;
			{
				std::lock_guard l(g_mutex);
				g_papyrus.push_back(reinterpret_cast<PapyrusCallback>(a_callback));
				vm = g_vm;
			}
			// VM への登録が済んだあとに届いた分は、その場で呼ぶ。
			if (vm) reinterpret_cast<PapyrusCallback>(a_callback)(vm);
			return true;
		}

		// ---- Task(メインスレッドで実行する処理)----
		void Task_AddTask(void* a_task)
		{
			auto* t = static_cast<SKSE::detail::TaskDelegate*>(a_task);
			if (!t) return;
			skyshim::mainthread::Post([t] { t->Run(); t->Dispose(); });
		}

		void Task_AddUITask(void* a_task)
		{
			auto* t = static_cast<SKSE::detail::UIDelegate_v1*>(a_task);
			if (!t) return;
			skyshim::mainthread::Post([t] { t->Run(); t->Dispose(); });
		}

		// ---- Messaging ----
		bool Msg_RegisterListener(PluginHandle a_listener, const char* a_sender, void* a_callback)
		{
			std::lock_guard   l(g_mutex);
			const std::size_t count = g_plugins.size() + (g_loading ? 1 : 0);
			if (a_listener > count || !a_callback) return false;
			if (g_listeners.size() < count + 1) g_listeners.resize(count + 1);

			const auto add = [&](PluginHandle a_target) {
				for (const auto& e : g_listeners[a_target])
					if (e.listener == a_listener) return;
				g_listeners[a_target].push_back({ a_listener, reinterpret_cast<MessageCallback>(a_callback) });
			};
			if (a_sender) {
				const PluginHandle target = Lookup(a_sender);
				if (target == kInvalidHandle || target >= g_listeners.size()) return false;
				add(target);
			} else {
				// 送り元の指定なし: いま読み込みずみの、自分以外のすべてのプラグインに登録する(SKSE と同じ)。
				for (PluginHandle t = 1; t < g_listeners.size(); ++t)
					if (t != a_listener) add(t);
			}
			return true;
		}

		bool Msg_Dispatch(PluginHandle a_sender, std::uint32_t a_type, void* a_data, std::uint32_t a_dataLen, const char* a_receiver)
		{
			std::vector<Listener> targets;
			const char*           senderName = nullptr;
			{
				std::lock_guard l(g_mutex);
				if (a_sender >= g_listeners.size()) return false;
				senderName = NameOf(a_sender);
				if (!senderName) return false;
				PluginHandle only = kInvalidHandle;
				if (a_receiver) {
					only = Lookup(a_receiver);
					if (only == kInvalidHandle) return false;
				}
				for (const auto& e : g_listeners[a_sender]) {
					if (only != kInvalidHandle && e.listener != only) continue;
					targets.push_back(e);
					if (only != kInvalidHandle) break;
				}
			}
			MessageData msg{ senderName, a_type, a_dataLen, a_data };
			for (const auto& t : targets) t.callback(&msg);
			return !targets.empty();
		}

		// SKSE のイベントの送り元(ModCallbackEvent、CameraEvent、CrosshairRefEvent、ActionEvent、NiNodeUpdateEvent)。
		// BSTEventSource は、すべて 0 の状態が「受け口なし」の正しい初期状態なので、0 で埋めた領域をそのまま渡す。
		// MOD イベント以外は、まだ送っていない(受け口の登録だけ受け付ける)。
		constexpr std::size_t kEventSources = 5;
		alignas(8) std::uint8_t g_eventSources[kEventSources][sizeof(RE::BSTEventSource<void*>)]{};

		void* Msg_GetEventDispatcher(std::uint32_t a_id)
		{
			if (a_id >= kEventSources) {
				Log("PLUGIN_API unknown event dispatcher %u", a_id);
				return nullptr;
			}
			return g_eventSources[a_id];
		}

		// ---- Object(SKSE 内部のオブジェクト。未実装: 0 で埋めた領域を返すだけ)----
		alignas(16) std::uint8_t g_delayFunctorManager[0x400]{};
		alignas(16) std::uint8_t g_objectRegistry[0x400]{};
		alignas(16) std::uint8_t g_persistentObjectStorage[0x400]{};

		::SKSEDelayFunctorManager&     Obj_GetDelayFunctorManager() { return *reinterpret_cast<::SKSEDelayFunctorManager*>(g_delayFunctorManager); }
		::SKSEObjectRegistry&          Obj_GetObjectRegistry() { return *reinterpret_cast<::SKSEObjectRegistry*>(g_objectRegistry); }
		::SKSEPersistentObjectStorage& Obj_GetPersistentObjectStorage() { return *reinterpret_cast<::SKSEPersistentObjectStorage*>(g_persistentObjectStorage); }

		// ---- Trampoline(分岐の中継用のメモリ)----
		struct Pool
		{
			std::uint8_t* base = nullptr;
			std::size_t   size = 0;
			std::size_t   used = 0;
			bool          tried = false;
		};
		Pool g_branchPool;  // 実行ファイルの近く
		Pool g_localPool;   // skyshim.dll の近く

		void* PoolAlloc(Pool& a_pool, void* a_module, std::size_t a_poolSize, std::size_t a_size, const char* a_name)
		{
			std::lock_guard l(g_mutex);
			if (!a_pool.tried) {
				a_pool.tried = true;
				a_pool.base = static_cast<std::uint8_t*>(win::AllocNear(a_module, a_poolSize));
				a_pool.size = a_pool.base ? a_poolSize : 0;
				Log("PLUGIN_TRAMPOLINE %s pool=%p size=0x%zX (module %p)", a_name, static_cast<void*>(a_pool.base), a_pool.size, a_module);
			}
			const std::size_t size = (a_size + 7) & ~static_cast<std::size_t>(7);
			if (!a_pool.base || a_pool.used + size > a_pool.size) return nullptr;
			void* p = a_pool.base + a_pool.used;
			a_pool.used += size;
			return p;
		}

		void* Tramp_AllocateFromBranchPool(PluginHandle, std::size_t a_size) { return PoolAlloc(g_branchPool, win::GameModule(), 0x40000, a_size, "branch"); }
		void* Tramp_AllocateFromLocalPool(PluginHandle, std::size_t a_size) { return PoolAlloc(g_localPool, win::SelfModule(), 0x10000, a_size, "local"); }

		// ---- SKSEInterface ----
		const SKSEScaleformInterface     g_scaleformInterface{ 2, &Scaleform_Register, &Scaleform_RegisterForInventory };
		const SKSEPapyrusInterface       g_papyrusInterface{ 1, &Papyrus_Register };
		const SKSETaskInterface          g_taskInterface{ 2, &Task_AddTask, &Task_AddUITask };
		const SKSEMessagingInterface     g_messagingInterface{ 2, &Msg_RegisterListener, &Msg_Dispatch, &Msg_GetEventDispatcher };
		const SKSEObjectInterface        g_objectInterface{ 1, &Obj_GetDelayFunctorManager, &Obj_GetObjectRegistry, &Obj_GetPersistentObjectStorage };
		const SKSETrampolineInterface    g_trampolineInterface{ 1, &Tramp_AllocateFromBranchPool, &Tramp_AllocateFromLocalPool };

		void* QueryInterface(std::uint32_t a_id)
		{
			switch (a_id) {
			case kScaleform: return const_cast<SKSEScaleformInterface*>(&g_scaleformInterface);
			case kPapyrus: return const_cast<SKSEPapyrusInterface*>(&g_papyrusInterface);
			case kSerialization: return serialization::Interface();
			case kTask: return const_cast<SKSETaskInterface*>(&g_taskInterface);
			case kMessaging: return const_cast<SKSEMessagingInterface*>(&g_messagingInterface);
			case kObject: return const_cast<SKSEObjectInterface*>(&g_objectInterface);
			case kTrampoline: return const_cast<SKSETrampolineInterface*>(&g_trampolineInterface);
			default:
				Log("PLUGIN_API unknown QueryInterface %u (plugin handle=%u)", a_id, g_current);
				return nullptr;
			}
		}

		PluginHandle  GetPluginHandle() { return g_current; }
		std::uint32_t GetReleaseIndex() { return kReleaseIndex; }

		const void* GetPluginInfo(const char* a_name)
		{
			std::lock_guard    l(g_mutex);
			const PluginHandle h = Lookup(a_name);
			return (h == kInvalidHandle || h == 0) ? nullptr : &g_plugins[h - 1].info;
		}

		SKSEInterface g_skse{};

#if defined(SKYRIM_SUPPORT_AE)
		// SKSEPlugin_Version(1.6 以降のプラグインが公開するデータ)。SKSE の SKSEPluginVersionData と同じ配置。
		struct VersionData
		{
			std::uint32_t dataVersion;
			std::uint32_t pluginVersion;
			char          name[256];
			char          author[256];
			char          supportEmail[252];
			std::uint32_t versionIndependenceEx;
			std::uint32_t versionIndependence;
			std::uint32_t compatibleVersions[16];
			std::uint32_t seVersionRequired;
		};
		static_assert(sizeof(VersionData) == 0x350);

		constexpr std::uint32_t kIndependent_AddressLibrary = 1 << 0, kIndependent_Signatures = 1 << 1, kIndependent_StructsPost629 = 1 << 2;
		constexpr std::uint32_t kIndependentEx_NoStructUse = 1 << 0;
		constexpr std::uint32_t kRuntime_1_6_629 = (1u << 24) | (6u << 16) | (629u << 4);

		// SKSE64 の PluginManager::CheckPluginCompatibility と同じ判定(順番も同じ)。
		const char* CheckVersionData(const VersionData* a_data, std::uint32_t a_runtime)
		{
			if (a_data->dataVersion != 1) return "disabled: unknown SKSEPlugin_Version format";
			if (!a_data->name[0]) return "disabled: no name specified";
			// 知らない印があれば断る(将来の、互換の無い変更への備え)。
			if (a_data->versionIndependence & ~(kIndependent_AddressLibrary | kIndependent_Signatures | kIndependent_StructsPost629))
				return "disabled: unsupported version independence method";
			const bool independent = (a_data->versionIndependence & (kIndependent_AddressLibrary | kIndependent_Signatures)) != 0;
			// 1.6.629 から、ゲームの構造体の大きさが変わった。版に依存しないと言うプラグインは、どちらの配置を使うかを示していなければならない
			// (示していないものは、1.6.629 より前の配置を使う。1.7.104 で読み込むと、メンバーの位置が合わずに落ちる)。
			if (independent && a_runtime >= kRuntime_1_6_629 && !(a_data->versionIndependence & kIndependent_StructsPost629) &&
				!(a_data->versionIndependenceEx & kIndependentEx_NoStructUse))
				return "disabled: only compatible with versions earlier than 1.6.629";
			if (!independent) {
				bool found = false;
				for (const auto v : a_data->compatibleVersions) {
					if (!v) break;
					if (v == a_runtime) { found = true; break; }
				}
				if (!found) return "disabled: not compatible with this game version";
			}
			if (a_data->seVersionRequired > kSkseVersion) return "disabled: requires a newer SKSE";
			return nullptr;
		}
#endif

		void RunPlugin(Plugin p, void* query, void* load, void* version, std::uint32_t a_runtime);

		void LoadOne(const std::wstring& a_path, std::uint32_t a_runtime)
		{
			Plugin p;
			p.file = win::Utf8(a_path.substr(a_path.find_last_of(L'\\') + 1));

			unsigned long error = 0;
			p.module = win::Load(a_path, error);
			if (!p.module) {
				Log("PLUGIN file=%s status=FAILED (LoadLibrary error %lu)", p.file.c_str(), error);
				return;
			}

			void* const query = win::Export(p.module, "SKSEPlugin_Query");
			void* const load = win::Export(p.module, "SKSEPlugin_Load");
			void* const version = win::Export(p.module, "SKSEPlugin_Version");
			if (win::Export(p.module, "SKSEPlugin_Preload")) Log("PLUGIN file=%s note: SKSEPlugin_Preload is not called", p.file.c_str());
			RunPlugin(std::move(p), query, load, version, a_runtime);
		}

		// SKSEPlugin_Query(または SKSEPlugin_Version)と SKSEPlugin_Load を、SKSE と同じ手順で呼ぶ。DLL のプラグインと、Skyshim に内蔵したプラグイン
		// (取り込んだ Scrambled Bugs など。p.module は nullptr)で共通。
		void RunPlugin(Plugin p, void* query, void* load, void* version, std::uint32_t a_runtime)
		{
			g_current = static_cast<PluginHandle>(g_plugins.size() + 1);
			const char* status = nullptr;
			bool        keepLoaded = false;  // 途中まで実行したプラグインは、割り込みが残っているかもしれないので外さない
#if defined(SKYRIM_SUPPORT_AE)
			(void)query;
			if (!load || !version) {
				status = (query && load) ? "not loaded: no SKSEPlugin_Version (built for 1.5.97 or older)" : "not an SKSE plugin";
			} else {
				const auto* data = static_cast<const VersionData*>(version);
				status = CheckVersionData(data, a_runtime);
				if (!status) p.info = { 1, data->name, data->pluginVersion };
			}
#else
			(void)a_runtime;
			if (!query || !load) {
				status = (version && load) ? "not loaded: no SKSEPlugin_Query (built for 1.6 or newer only)" : "not an SKSE plugin";
			} else {
				const int r = win::CallQuery(query, &g_skse, &p.info);
				if (r < 0) { status = "disabled: exception in SKSEPlugin_Query"; keepLoaded = true; }
				else if (r == 0) status = "reported as incompatible during query";
				else if (!p.info.name) status = "disabled: no name specified";
			}
#endif
			if (!status) {
				// SKSEPlugin_Load の中で、プラグインは受け口などを登録し、割り込みを設置することがある。false を返したり例外で
				// 止まったりしたときは、登録を取り消し、DLL は解放しない(設置ずみの割り込みや、取り消せない登録が残っていても、
				// その先のコードが消えないように)。SKSE64 は解放するが、登録が残って、解放ずみのコードを呼ぶことがある。
				std::size_t scaleformBefore = 0, papyrusBefore = 0;
				{
					std::lock_guard l(g_mutex);
					scaleformBefore = g_scaleform.size();
					papyrusBefore = g_papyrus.size();
				}
				const int r = win::CallLoad(load, &g_skse);
				if (r < 0) status = "disabled: exception in SKSEPlugin_Load";
				else if (r == 0) status = "reported as incompatible during load";
				if (status) {
					keepLoaded = true;
					std::lock_guard l(g_mutex);
					for (auto& list : g_listeners) std::erase_if(list, [](const Listener& a_e) { return a_e.listener == g_current; });
					if (g_current < g_listeners.size()) g_listeners[g_current].clear();
					if (g_scaleform.size() > scaleformBefore) g_scaleform.resize(scaleformBefore);
					if (g_papyrus.size() > papyrusBefore) g_papyrus.resize(papyrusBefore);
					serialization::Forget(g_current);
					Log("PLUGIN file=%s note: registrations made during SKSEPlugin_Load were removed; the DLL stays loaded", p.file.c_str());
				}
			}

			if (!status) {
				Log("PLUGIN file=%s name=%s version=%08X handle=%u status=loaded", p.file.c_str(), p.info.name, p.info.version, g_current);
				std::lock_guard l(g_mutex);
				g_plugins.push_back(std::move(p));
			} else {
				Log("PLUGIN file=%s name=%s status=%s", p.file.c_str(), p.info.name ? p.info.name : "-", status);
				if (!keepLoaded && p.module) win::Free(p.module);
			}
		}

		// Skyshim に内蔵したプラグイン(AddInternalPlugin で登録したもの)。DLL のプラグインより先に、同じ手順で読み込む。
		struct InternalPlugin
		{
			std::string file;
			void*       query;
			void*       load;
		};
		std::vector<InternalPlugin> g_internalPlugins;

		// ロードの完了を、kPostLoadGame として知らせる(SKSE はロード処理の呼び出しを包んで送る。ここではゲームのイベントで代用する)。
		class LoadGameSink : public RE::BSTEventSink<RE::TESLoadGameEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESLoadGameEvent*, RE::BSTEventSource<RE::TESLoadGameEvent>*) override
			{
				Dispatch(kPostLoadGame, reinterpret_cast<void*>(static_cast<std::uintptr_t>(1)), 1);
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		LoadGameSink g_loadGameSink;

		const char* MessageName(std::uint32_t a_type)
		{
			static const char* const names[] = { "PostLoad", "PostPostLoad", "PreLoadGame", "PostLoadGame", "SaveGame", "DeleteGame", "InputLoaded", "NewGame", "DataLoaded" };
			return a_type < std::size(names) ? names[a_type] : "?";
		}

		// ---- メッセージ用の割り込み(SKSE64 と同じ場所)----
		// SKSE64 は、ゲームの関数の中の call 命令を書き換えて、その前後でメッセージを送る(Hooks_Event.cpp、Hooks_Data.cpp、Hooks_SaveLoad.cpp)。
		// 場所は、「呼び出し元の関数の ID」と「呼び出し先の関数の ID」の組で持ち、呼び出し元の中から、呼び出し先への call を探す。
		// 関数の中の位置は版ごとに違うが、この探し方なら位置を版ごとに書かなくてよい(docs\BUILD.md の 10.6 に、確かめた位置の一覧がある)。
		std::atomic_bool g_inputHooked{ false }, g_dataHooked{ false }, g_loadHooked{ false };
		std::uintptr_t   g_origCtor = 0, g_origLoadScripts = 0, g_origNewGame = 0;

		// PlayerControls の構築の直後に kInputLoaded。
		void* PlayerControlsCtor_Hook(void* a_this)
		{
			void* const result = reinterpret_cast<void* (*)(void*)>(g_origCtor)(a_this);
			Dispatch(kInputLoaded, nullptr, 0);
			return result;
		}

		// TESDataHandler のスクリプトの読み込み(データの読み込みの最後)の直後に kDataLoaded。データの読み込み用のスレッドで呼ばれる。
		std::uint32_t LoadScripts_Hook(void* a_this)
		{
			const std::uint32_t result = reinterpret_cast<std::uint32_t (*)(void*)>(g_origLoadScripts)(a_this);
			Dispatch(kDataLoaded, nullptr, 0);
			return result;
		}

		// ニューゲームの処理(TESQuest)の直後に kNewGame(データはそのクエスト)。その前に、プラグインの保存データを初期化させる。
		std::uint8_t NewGame_Hook(void* a_this, std::uint8_t* a_unk1, std::uint8_t a_unk2)
		{
			serialization::Revert();
			const std::uint8_t result = reinterpret_cast<std::uint8_t (*)(void*, std::uint8_t*, std::uint8_t)>(g_origNewGame)(a_this, a_unk1, a_unk2);
			Dispatch(kNewGame, a_this, sizeof(void*));
			return result;
		}

		std::uintptr_t g_origSave = 0, g_origLoad = 0, g_origDelete = 0;

		// セーブとロードの処理に渡される構造体から、セーブの名前を読む。名前へのポインタは +0xBB0 にある
		// (SKSE64 2.2.6 が 1.6.1170 で使っている位置。1.5.97 と 1.7.104 でも、同じ構造体の +0xBC4 と +0xBC8 を同じ形で使っているので、同じ配置)。
		// 念のため、読める場所を指していて、表示できる文字だけの、長すぎない文字列であることを確かめる。違えば、空の名前にする。
		std::string SaveNameOf(const std::uint64_t* a_params)
		{
			constexpr std::size_t kNameOffset = 0xBB0;
			if (!a_params || !win::IsReadable(a_params, kNameOffset + sizeof(void*))) return {};
			const char* name = nullptr;
			std::memcpy(&name, reinterpret_cast<const std::uint8_t*>(a_params) + kNameOffset, sizeof(name));
			if (!name || !win::IsReadable(name, 1)) return {};
			std::string out;
			for (std::size_t i = 0; i < 260; ++i) {
				if (!win::IsReadable(name + i, 1)) return {};
				const auto c = static_cast<unsigned char>(name[i]);
				if (c == 0) return out;
				if (c < 0x20) return {};
				out.push_back(static_cast<char>(c));
			}
			return {};
		}

		// セーブ: 前に kSaveGame(データはセーブの名前)。ゲームのセーブが終わったら、.skse(co-save)を書く。
		// (SKSE は、ゲームのセーブの途中、Papyrus の保存のときに書く。できるファイルは同じ。)
		void SaveGame_Hook(void* a_this, std::uint64_t* a_params)
		{
			std::string name = SaveNameOf(a_params);
			Log("PLUGIN_SAVE name=%s", name.empty() ? "(unknown)" : name.c_str());
			serialization::SetSaveName(name);
			Dispatch(kSaveGame, name.data(), static_cast<std::uint32_t>(name.size()));
			reinterpret_cast<void (*)(void*, std::uint64_t*)>(g_origSave)(a_this, a_params);
			serialization::Save();
			serialization::SetSaveName({});
		}

		// ロード: 前に kPreLoadGame(データはセーブの名前)と、プラグインの保存データの初期化。ロードが成功したら .skse を読ませ、最後に kPostLoadGame(データは成否)。
		// 引数は、1.5.97 と 1.6.1170 では 5 個、1.7.104 では 6 個(呼び出しの前の命令で確認)。6 個ぶんをそのまま渡す(少ない版では、余分な 1 個は使われない)。
		bool LoadGame_Hook(void* a_this, std::uint64_t* a_params, std::uint32_t a_unk1, std::uint32_t a_unk2, void* a_unk3, std::uint64_t a_unk4)
		{
			std::string name = SaveNameOf(a_params);
			Log("PLUGIN_LOAD name=%s", name.empty() ? "(unknown)" : name.c_str());
			serialization::SetSaveName(name);
			Dispatch(kPreLoadGame, name.data(), static_cast<std::uint32_t>(name.size()));
			serialization::Revert();
			const bool result = reinterpret_cast<bool (*)(void*, std::uint64_t*, std::uint32_t, std::uint32_t, void*, std::uint64_t)>(g_origLoad)(a_this, a_params, a_unk1, a_unk2, a_unk3, a_unk4);
			if (result) serialization::Load();
			Dispatch(kPostLoadGame, reinterpret_cast<void*>(static_cast<std::uintptr_t>(result ? 1 : 0)), 1);
			serialization::SetSaveName({});
			return result;
		}

		// セーブの削除: 前に kDeleteGame(データはセーブの名前)。セーブが消えたら、同じ名前の .skse も消す。
		void DeleteSavegame_Hook(void* a_this, const char* a_name, std::uint32_t a_unk1)
		{
			std::string name = a_name ? a_name : "";
			Dispatch(kDeleteGame, name.data(), static_cast<std::uint32_t>(name.size()));
			reinterpret_cast<void (*)(void*, const char*, std::uint32_t)>(g_origDelete)(a_this, a_name, a_unk1);
			serialization::DeleteSave(name);
		}

		// a_func の関数の先頭から 0x1000 バイトの中で、a_target を呼ぶ最初の call(E8 rel32)の場所を返す(無ければ 0)。
		std::uintptr_t FindCall(std::uintptr_t a_func, std::uintptr_t a_target)
		{
			const auto* p = reinterpret_cast<const std::uint8_t*>(a_func);
			for (std::size_t i = 0; i < 0x1000; ++i) {
				if (p[i] != 0xE8) continue;
				std::int32_t rel = 0;
				std::memcpy(&rel, p + i + 1, sizeof(rel));
				if (a_func + i + 5 + rel == a_target) return a_func + i;
			}
			return 0;
		}

		bool HookCall(SKSE::Trampoline& a_trampoline, const char* a_name, REL::ID a_caller, REL::ID a_target, std::uintptr_t a_hook, std::uintptr_t& a_original)
		{
			const std::uintptr_t func = a_caller.address(), target = a_target.address();
			const std::uintptr_t site = FindCall(func, target);
			if (!site) {
				Log("PLUGIN_%s_HOOK=FAIL (no call to %p in the function at %p)", a_name, reinterpret_cast<void*>(target), reinterpret_cast<void*>(func));
				return false;
			}
			a_original = a_trampoline.write_call<5>(site, a_hook);
			Log("PLUGIN_%s_HOOK=PASS site=%p (function +0x%llX)", a_name, reinterpret_cast<void*>(site), static_cast<unsigned long long>(site - func));
			return true;
		}

		// ---- SKSE のイベントをプラグインへ送る(問題 66)----
		// NiNodeUpdate: SKSE は、Actor::QueueNiNodeUpdate(CommonLib の DoReset3D)の中の、装備の 3D の作り直し(AIProcess::Update3DModel)の
		// 呼び出しのあとで送る。同じ呼び出しに割り込む。RaceMenu の skee64.dll が、これを受けて、ボディのモーフやノードの変形をかけ直す。
		std::uintptr_t g_origUpdate3DModel = 0;

		void Update3DModel_Hook(RE::AIProcess* a_process, RE::Actor* a_actor)
		{
			reinterpret_cast<void (*)(RE::AIProcess*, RE::Actor*)>(g_origUpdate3DModel)(a_process, a_actor);
			auto* source = reinterpret_cast<RE::BSTEventSource<SKSE::NiNodeUpdateEvent>*>(g_eventSources[4]);
			if (!a_actor || source->sinks.empty()) return;
			SKSE::NiNodeUpdateEvent ev{ a_actor };
			source->SendEvent(&ev);
			static std::atomic_bool s_logged{ false };
			if (!s_logged.exchange(true)) Log("PLUGIN_EVENT NiNodeUpdate first send (actor %08X)", a_actor->GetFormID());
		}

		// Camera: SKSE は、カメラの状態の切り替え(TESCamera::SetState)のあとで、前と後の状態を送る。Skyshim は、フレームごとに
		// プレイヤーのカメラの状態を見て、変わっていたら送る(照準の変化と同じやり方。送るのは、変わった次のフレームの初め)。HDT-SMP が使う。
		RE::TESCameraState* g_lastCameraState = nullptr;

		void PollCamera()
		{
			auto* source = reinterpret_cast<RE::BSTEventSource<SKSE::CameraEvent>*>(g_eventSources[1]);
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera) return;
			auto* current = camera->currentState.get();
			if (current == g_lastCameraState) return;
			auto* previous = std::exchange(g_lastCameraState, current);
			if (source->sinks.empty() || !previous) return;  // 最初の 1 回は、比べる前の状態が無いので送らない
			SKSE::CameraEvent ev{ previous, current };
			source->SendEvent(&ev);
			static bool s_logged = false;
			if (!std::exchange(s_logged, true)) Log("PLUGIN_EVENT Camera first send (state %u -> %u)", static_cast<unsigned>(previous->id), static_cast<unsigned>(current->id));
		}

		void InstallMessageHooks()
		{
			static SKSE::Trampoline trampoline;
			trampoline.create(256);
			HookCall(trampoline, "NINODE_UPDATE", RELOCATION_ID(39181, 40255), RELOCATION_ID(38404, 39395), reinterpret_cast<std::uintptr_t>(&Update3DModel_Hook), g_origUpdate3DModel);
			skyshim::mainthread::AddFrameCallback(&PollCamera);
			g_inputHooked = HookCall(trampoline, "INPUT_LOADED", RELOCATION_ID(35546, 36545), RELOCATION_ID(41257, 42336), reinterpret_cast<std::uintptr_t>(&PlayerControlsCtor_Hook), g_origCtor);
			g_dataHooked = HookCall(trampoline, "DATA_LOADED", RELOCATION_ID(35554, 36553), RELOCATION_ID(13657, 13766), reinterpret_cast<std::uintptr_t>(&LoadScripts_Hook), g_origLoadScripts);
			HookCall(trampoline, "NEW_GAME", RELOCATION_ID(51246, 52118), RELOCATION_ID(24481, 25003), reinterpret_cast<std::uintptr_t>(&NewGame_Hook), g_origNewGame);
#if defined(SKYRIM_SUPPORT_AE)
			HookCall(trampoline, "SAVE_GAME", REL::ID(35727), REL::ID(35599), reinterpret_cast<std::uintptr_t>(&SaveGame_Hook), g_origSave);
			g_loadHooked = HookCall(trampoline, "LOAD_GAME", REL::ID(442580), REL::ID(35600), reinterpret_cast<std::uintptr_t>(&LoadGame_Hook), g_origLoad);
			HookCall(trampoline, "DELETE_GAME", REL::ID(35533), REL::ID(35726), reinterpret_cast<std::uintptr_t>(&DeleteSavegame_Hook), g_origDelete);
			HookCall(trampoline, "DELETE_GAME2", REL::ID(35535), REL::ID(35726), reinterpret_cast<std::uintptr_t>(&DeleteSavegame_Hook), g_origDelete);
#else
			// 1.5.97 では、セーブの処理を呼ぶ場所が 2 つある(同じ形の関数が 2 つ)。
			HookCall(trampoline, "SAVE_GAME", REL::ID(34818), REL::ID(34676), reinterpret_cast<std::uintptr_t>(&SaveGame_Hook), g_origSave);
			HookCall(trampoline, "SAVE_GAME2", REL::ID(34823), REL::ID(34676), reinterpret_cast<std::uintptr_t>(&SaveGame_Hook), g_origSave);
			g_loadHooked = HookCall(trampoline, "LOAD_GAME", REL::ID(34872), REL::ID(34677), reinterpret_cast<std::uintptr_t>(&LoadGame_Hook), g_origLoad);
			HookCall(trampoline, "DELETE_GAME", REL::ID(34613), REL::ID(34817), reinterpret_cast<std::uintptr_t>(&DeleteSavegame_Hook), g_origDelete);
			HookCall(trampoline, "DELETE_GAME2", REL::ID(34615), REL::ID(34817), reinterpret_cast<std::uintptr_t>(&DeleteSavegame_Hook), g_origDelete);
#endif
		}
	}

	void LoadAll(LogFn a_log, const std::filesystem::path& a_gameDir, std::uint32_t a_runtime, const std::filesystem::path& a_extraDir, bool a_loadDlls)
	{
		g_log = a_log;
		g_skse = { kSkseVersion, a_runtime, 0, 0, &QueryInterface, &GetPluginHandle, &GetReleaseIndex, &GetPluginInfo };
		g_listeners.resize(1);
		serialization::Init(a_log, kSkseVersion, a_runtime);
		skyshim::events::InstallSerialization();  // Papyrus のイベントの登録の保存と復元

		std::vector<std::wstring> files;
		std::vector<std::filesystem::path> dirs{ a_gameDir / L"Data" / L"SKSE" / L"Plugins" };
		if (!a_extraDir.empty()) dirs.push_back(a_extraDir);
		for (const auto& dir : dirs) {
			if (!a_loadDlls) break;  // noplugins.txt など
			const auto found = win::ListDlls(dir.wstring());
			Log("PLUGIN_DIR=%s dlls=%zu", win::Utf8(dir.wstring()).c_str(), found.size());
			files.insert(files.end(), found.begin(), found.end());
		}

		// 読み込まないと決めた DLL(同じ機能を Skyshim が持っているもの)を外す。
		std::erase_if(files, [](const std::wstring& a_file) {
			const auto name = a_file.substr(a_file.find_last_of(L'\\') + 1);
			for (const auto& [skip, reason] : g_skipped) {
				if (_wcsicmp(name.c_str(), skip.c_str()) != 0) continue;
				Log("PLUGIN file=%s status=skipped (%s)", win::Utf8(name).c_str(), reason.c_str());
				return true;
			}
			return false;
		});

		// メッセージ用の割り込みは、プラグインより先に設置する(SKSE と同じ順。プラグインが同じ場所に割り込んでも、つながるようにする)。
		// セーブ・ロードの割り込みは、プラグインが無くても設置する(Skyshim 自身のイベントの登録を、セーブに保存するため。問題 52)。
		InstallMessageHooks();

		g_loading = true;
		for (const auto& ip : g_internalPlugins) {
			Plugin p;
			p.file = ip.file;
			RunPlugin(std::move(p), ip.query, ip.load, nullptr, a_runtime);
		}
		for (const auto& f : files) LoadOne(f, a_runtime);
		g_loading = false;
		g_current = 0;
		// 数には、内蔵のプラグイン(AddInternalPlugin)も含める。
		Log("PLUGINS_LOADED=%zu of %zu (built-in %zu; reported SKSE %08X, runtime %08X)", g_plugins.size(), files.size() + g_internalPlugins.size(), g_internalPlugins.size(), kSkseVersion, a_runtime);

		Dispatch(kPostLoad, nullptr, 0);
		Dispatch(kPostPostLoad, nullptr, 0);
	}

	std::size_t Count()
	{
		std::lock_guard l(g_mutex);
		return g_plugins.size();
	}

	void ForEachLoaded(void (*a_fn)(const char*, const char*, std::uint32_t, void*), void* a_ctx)
	{
		// クラッシュの最中にも呼ばれるので、ロックは取らない(読み込みは起動時に終わっていて、その後は変わらない)。
		for (const auto& p : g_plugins) a_fn(p.file.c_str(), p.info.name ? p.info.name : "-", p.info.version, a_ctx);
	}

	void AddInternalListener(void (*a_fn)(Message))
	{
		std::lock_guard l(g_mutex);
		g_internal.push_back(a_fn);
	}

	void AddInternalPlugin(const char* a_file, void* a_query, void* a_load)
	{
		std::lock_guard l(g_mutex);
		g_internalPlugins.push_back({ a_file, a_query, a_load });
	}

	void AddInternalPapyrus(bool (*a_fn)(RE::BSScript::IVirtualMachine*))
	{
		Papyrus_Register(reinterpret_cast<void*>(a_fn));
	}

	void SetSkipped(const wchar_t* a_fileName, const char* a_reason)
	{
		std::lock_guard l(g_mutex);
		g_skipped.emplace_back(a_fileName, a_reason);
	}

	bool DeleteSaveForTest(const char* a_name)
	{
		if (!g_origDelete) return false;
		DeleteSavegame_Hook(RE::BGSSaveLoadManager::GetSingleton(), a_name, 0);
		return true;
	}

	void ClearSkipped(const wchar_t* a_fileName)
	{
		std::lock_guard l(g_mutex);
		std::erase_if(g_skipped, [&](const auto& s) { return _wcsicmp(s.first.c_str(), a_fileName) == 0; });
	}

	void Dispatch(Message a_type, void* a_data, std::uint32_t a_dataLen)
	{
		std::size_t                    listeners = 0;
		std::vector<void (*)(Message)> internal;
		{
			std::lock_guard l(g_mutex);
			internal = g_internal;
			if (g_listeners.empty() && internal.empty()) return;
			if (!g_listeners.empty()) listeners = g_listeners[0].size();
		}
		Log("PLUGIN_MESSAGE %s listeners=%zu internal=%zu", MessageName(a_type), listeners, internal.size());
		for (auto* fn : internal) fn(a_type);
		if (listeners) Msg_Dispatch(0, a_type, a_data, a_dataLen, nullptr);
		// プラグインが SKSE のイベント(GetEventDispatcher)に受け口を登録したかを記録する(問題 66 の調査)。
		if (a_type == kDataLoaded || a_type == kPostLoadGame || a_type == kNewGame) {
			static const char* const kNames[kEventSources] = { "ModEvent", "Camera", "CrosshairRef", "Action", "NiNodeUpdate" };
			char buf[256];
			int  n = std::snprintf(buf, sizeof(buf), "PLUGIN_EVENT_SINKS after %s:", MessageName(a_type));
			for (std::size_t i = 0; i < kEventSources && n > 0 && n < static_cast<int>(sizeof(buf)); ++i) {
				auto* src = reinterpret_cast<RE::BSTEventSource<void*>*>(g_eventSources[i]);
				n += std::snprintf(buf + n, sizeof(buf) - n, " %s=%u", kNames[i], static_cast<unsigned>(src->sinks.size() + src->pendingRegisters.size()));
			}
			Log("%s", buf);
			// 受け口ごとに、その仮想関数の表がある DLL の名前(どのプラグインの受け口か)。
			for (std::size_t i = 0; i < kEventSources; ++i) {
				auto*      src = reinterpret_cast<RE::BSTEventSource<void*>*>(g_eventSources[i]);
				const auto describe = [&](RE::BSTEventSink<void*>* a_sink) {
					const void* vtbl = a_sink ? *reinterpret_cast<void* const*>(a_sink) : nullptr;
					Log("PLUGIN_EVENT_SINK %s %s", kNames[i], win::ModuleNameOf(vtbl).c_str());
				};
				for (auto* s : src->sinks) describe(s);
				for (auto* s : src->pendingRegisters) describe(s);
			}
		}
	}

	void NotifyInputLoaded()
	{
		// 割り込み(PlayerControls の構築の直後)で送れているときは、何もしない。設置に失敗したときだけ、ここから送る。
		static std::atomic_bool done{ false };
		if (g_inputHooked || Count() == 0 || done.exchange(true)) return;
		skyshim::mainthread::Post([] { Dispatch(kInputLoaded, nullptr, 0); });
	}

	void NotifyDataLoaded()
	{
		static std::atomic_bool done{ false };
		bool                    anyInternal = false;
		{
			std::lock_guard l(g_mutex);
			anyInternal = !g_internal.empty();
		}
		if ((Count() == 0 && !anyInternal) || done.exchange(true)) return;
		skyshim::mainthread::Post([] {
			// kDataLoaded は、割り込み(データの読み込みの直後)で送れているときは送らない。
			if (!g_dataHooked) Dispatch(kDataLoaded, nullptr, 0);
			// kPostLoadGame は、ロードの割り込みが無い版(1.5.97)では、ゲームのイベントで代用する。
			if (!g_loadHooked) {
				if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) holder->AddEventSink<RE::TESLoadGameEvent>(&g_loadGameSink);
			}
		});
	}

	void OnPapyrusRegister(RE::BSScript::IVirtualMachine* a_vm)
	{
		std::vector<PapyrusCallback> callbacks;
		{
			std::lock_guard l(g_mutex);
			g_vm = a_vm;
			callbacks = g_papyrus;
		}
		for (const auto cb : callbacks) cb(a_vm);
		if (!callbacks.empty()) Log("PLUGIN_PAPYRUS callbacks=%zu", callbacks.size());
	}

	void OnScaleformInject(RE::GFxMovieView* a_view, RE::GFxValue& a_plugins)
	{
		std::vector<ScaleformPlugin> list;
		{
			std::lock_guard l(g_mutex);
			list = g_scaleform;
		}
		for (const auto& s : list) {
			RE::GFxValue obj;
			a_view->CreateObject(&obj);
			s.callback(a_view, &obj);
			a_plugins.SetMember(s.name.c_str(), obj);
		}
	}

	void NotifyModEvent(const std::string& a_event, const std::string& a_str, float a_num, RE::TESForm* a_sender)
	{
		auto* source = reinterpret_cast<RE::BSTEventSource<SKSE::ModCallbackEvent>*>(g_eventSources[0]);
		if (source->sinks.empty()) return;
		SKSE::ModCallbackEvent ev{ RE::BSFixedString(a_event.c_str()), RE::BSFixedString(a_str.c_str()), a_num, a_sender };
		source->SendEvent(&ev);
	}
}
