// SKSE プラグイン(Data\SKSE\Plugins の DLL)の読み込みと、プラグインに渡す機能(Skyrim LE)。
//
// 手順は SKSE 1.7.3 の PluginManager と同じ:
//   1. フォルダの *.dll を順に LoadLibrary し、SKSEPlugin_Query → SKSEPlugin_Load を呼ぶ。
//   2. 全部終わったら、kMessage_PostLoad、kMessage_PostPostLoad を送る。
// そのあとのメッセージは、SKSE と同じ場所の call に割り込んで送る(Hooks_Data.cpp、Hooks_SaveLoad.cpp、Hooks_Event.cpp)。
#include "plugin_host.h"
#include "serialization.h"

#include "../game/scaleform.h"
#include "../game/types.h"
#include "../hook.h"
#include "../mainthread.h"

#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <cstring>
#include <deque>
#include <filesystem>
#include <mutex>
#include <set>
#include <vector>

namespace skyshim::le::plugins
{
	using namespace skyshim::le::game;

	namespace
	{
		using PluginHandle = std::uint32_t;
		constexpr PluginHandle kInvalidHandle = 0xFFFFFFFF;

		// プラグインに知らせる版(SKSE の形式で詰めた値)。SKSE 1.7.3 と Skyrim 1.9.32.0 のもの。
		constexpr std::uint32_t kSkseVersion = 0x01070030;
		constexpr std::uint32_t kRuntimeVersion = 0x09200000;
		constexpr std::uint32_t kReleaseIndex = 48;

		// ---- SKSE 1.7.3 の PluginAPI.h と同じ配置 ----
		enum : std::uint32_t { kInterface_Scaleform = 1, kInterface_Papyrus, kInterface_Serialization, kInterface_Task, kInterface_Messaging };

		enum Message : std::uint32_t
		{
			kPostLoad = 0,
			kPostPostLoad,
			kPreLoadGame,
			kPostLoadGame,
			kSaveGame,
			kDeleteGame,
			kInputLoaded,
			kNewGame,
			kDataLoaded,
		};

		struct PluginInfo
		{
			std::uint32_t infoVersion;
			const char*   name;
			std::uint32_t version;
		};

		struct SKSEInterface
		{
			std::uint32_t skseVersion;
			std::uint32_t runtimeVersion;
			std::uint32_t editorVersion;
			std::uint32_t isEditor;
			void*         (*QueryInterface)(std::uint32_t);
			PluginHandle  (*GetPluginHandle)();
			std::uint32_t (*GetReleaseIndex)();
		};

		struct MessageData
		{
			const char*   sender;
			std::uint32_t type;
			std::uint32_t dataLen;
			void*         data;
		};

		class TaskDelegate
		{
		public:
			virtual void Run() = 0;
			virtual void Dispose() = 0;
		};

		using QueryFn = bool (*)(const SKSEInterface*, PluginInfo*);
		using LoadFn = bool (*)(const SKSEInterface*);
		using MessageCallback = void (*)(MessageData*);
		using ScaleformCallback = bool (*)(GFxMovieView*, GFxValue*);
		using InventoryCallback = void (*)(GFxMovieView*, GFxValue*, void*);
		using PapyrusCallback = bool (*)(VMClassRegistry*);

		struct ScaleformInterface
		{
			std::uint32_t interfaceVersion;
			bool          (*Register)(const char*, ScaleformCallback);
			void          (*RegisterForInventory)(InventoryCallback);
		};

		struct TaskInterface
		{
			std::uint32_t interfaceVersion;
			void          (*AddTask)(TaskDelegate*);
			void          (*AddUITask)(TaskDelegate*);  // UIDelegate_v1 も、Run と Dispose の 2 つの仮想関数(同じ並び)
		};

		struct PapyrusInterface
		{
			std::uint32_t interfaceVersion;
			bool          (*Register)(PapyrusCallback);
		};

		struct MessagingInterface
		{
			std::uint32_t interfaceVersion;
			bool          (*RegisterListener)(PluginHandle, const char*, MessageCallback);
			bool          (*Dispatch)(PluginHandle, std::uint32_t, void*, std::uint32_t, const char*);
			void*         (*GetEventDispatcher)(std::uint32_t);
		};

		// ---- 状態 ----
		struct Plugin
		{
			HMODULE     module = nullptr;
			std::string file;
			PluginInfo  info{};
		};

		struct Listener
		{
			PluginHandle    listener;
			MessageCallback callback;
			bool            anySender = false;  // 送り元の指定なし(nullptr)で登録したもの
		};

		struct ScaleformPlugin
		{
			std::string       name;
			ScaleformCallback callback;
		};

		void (*g_log)(const char*, ...) = nullptr;
		std::recursive_mutex               g_mutex;
		std::deque<Plugin>                 g_plugins;    // ハンドル = 添字 + 1(0 は SKSE 自身)
		PluginHandle                       g_current = 0;
		bool                               g_loading = false;
		std::vector<std::vector<Listener>> g_listeners;  // 添字 = 送り元のハンドル
		std::vector<ScaleformPlugin>       g_scaleform;
		std::vector<PapyrusCallback>       g_papyrus;
		VMClassRegistry*                   g_registry = nullptr;
		std::set<std::string>              g_notes;
		std::vector<InternalListener>      g_internal;  // Skyshim の中の機能の受け口
		std::vector<FormDeleteListener>    g_formDelete;  // フォームの削除を受け取る Skyshim の中の機能
		std::vector<std::pair<std::wstring, std::string>> g_skipped;  // 読み込まない DLL の名前と理由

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
			if (!g_notes.insert(std::string(a_what) + "|" + std::to_string(a_handle)).second) return;
			const char* name = NameOf(a_handle);
			if (g_log) g_log("PLUGIN_API_NOT_IMPLEMENTED %s (plugin handle=%u %s)", a_what, a_handle, name ? name : "(loading)");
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
		bool Scaleform_Register(const char* a_name, ScaleformCallback a_callback)
		{
			if (!a_name || !a_callback) return false;
			std::lock_guard l(g_mutex);
			for (const auto& s : g_scaleform)
				if (_stricmp(s.name.c_str(), a_name) == 0) return false;  // 同じ名前の二重登録は断る(SKSE と同じ)
			g_scaleform.push_back({ a_name, a_callback });
			return true;
		}

		void Scaleform_RegisterForInventory(InventoryCallback)
		{
			NoteOnce("Scaleform.RegisterForInventory (callback is never called)", g_current);
		}

		// ---- Papyrus ----
		bool Papyrus_Register(PapyrusCallback a_callback)
		{
			if (!a_callback) return false;
			VMClassRegistry* registry = nullptr;
			{
				std::lock_guard l(g_mutex);
				g_papyrus.push_back(a_callback);
				registry = g_registry;
			}
			// 登録が済んだあとに届いた分は、その場で呼ぶ。
			if (registry) a_callback(registry);
			return true;
		}

		// ---- Serialization(セーブへの保存)は serialization.cpp ----

		// ---- Task(メインスレッドで実行する処理)----
		void Task_Add(TaskDelegate* a_task)
		{
			if (!a_task) return;
			mainthread::PostGame([a_task] { a_task->Run(); a_task->Dispose(); });
		}

		// ---- Messaging ----
		bool Msg_RegisterListener(PluginHandle a_listener, const char* a_sender, MessageCallback a_callback)
		{
			std::lock_guard   l(g_mutex);
			const std::size_t count = g_plugins.size() + (g_loading ? 1 : 0);
			if (a_listener > count || !a_callback) return false;
			if (g_listeners.size() < count + 1) g_listeners.resize(count + 1);

			const auto add = [&](PluginHandle a_target) {
				for (const auto& e : g_listeners[a_target])
					if (e.listener == a_listener) return;
				g_listeners[a_target].push_back({ a_listener, a_callback, a_sender == nullptr });
			};
			if (a_sender) {
				const PluginHandle target = Lookup(a_sender);
				if (target == kInvalidHandle || target >= g_listeners.size()) return false;
				add(target);
			} else {
				// 送り元の指定なし: 自分以外のすべてのプラグインに登録する。表は読み込みの前に DLL の数だけ確保してあるので、
				// あとから読み込まれるプラグインにも付く(SKSE と同じ。以前は読み込みずみの分だけで、あとのプラグインからの
				// Dispatch が届かなかった。例: SexLabUtil.dll から nioverride.dll へのインターフェースの受け渡し)。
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
		// EventDispatcher(0x30 バイト)は、すべて 0 の状態が「受け口なし」の正しい初期状態なので、0 で埋めた領域をそのまま渡す。
		// プラグインは、ゲーム本体の関数(AddEventSink_Internal 0x006E3E30)でここに受け口を登録する。
		// MOD イベント以外は、まだ送っていない(受け口の登録だけ受け付ける)。
		constexpr std::size_t kEventDispatchers = 5;
		constexpr std::size_t kEventDispatcherSize = 0x30;
		alignas(4) std::uint8_t g_eventDispatchers[kEventDispatchers][kEventDispatcherSize]{};

		void* Msg_GetEventDispatcher(std::uint32_t a_id)
		{
			if (a_id >= kEventDispatchers) {
				if (g_log) g_log("PLUGIN_API unknown event dispatcher %u", a_id);
				return nullptr;
			}
			return g_eventDispatchers[a_id];
		}

		const char* MessageName(std::uint32_t a_type)
		{
			static const char* const names[] = { "PostLoad", "PostPostLoad", "PreLoadGame", "PostLoadGame", "SaveGame", "DeleteGame", "InputLoaded", "NewGame", "DataLoaded" };
			return a_type < std::size(names) ? names[a_type] : "?";
		}

		// 「SKSE」からのメッセージを送る。
		void Dispatch(Message a_type, void* a_data, std::uint32_t a_dataLen)
		{
			for (const auto fn : g_internal) fn(a_type, a_data);  // 登録は LoadAll の前に終わっているので、鍵は要らない
			std::size_t listeners = 0;
			{
				std::lock_guard l(g_mutex);
				if (g_listeners.empty()) return;
				listeners = g_listeners[0].size();
			}
			if (g_log) g_log("PLUGIN_MESSAGE %s listeners=%u", MessageName(a_type), static_cast<unsigned>(listeners));
			if (listeners) Msg_Dispatch(0, a_type, a_data, a_dataLen, nullptr);
		}

		// ---- SKSEInterface ----
		const ScaleformInterface     g_scaleformInterface{ 2, &Scaleform_Register, &Scaleform_RegisterForInventory };
		const PapyrusInterface       g_papyrusInterface{ 1, &Papyrus_Register };
		const TaskInterface         g_taskInterface{ 2, &Task_Add, &Task_Add };
		const MessagingInterface     g_messagingInterface{ 2, &Msg_RegisterListener, &Msg_Dispatch, &Msg_GetEventDispatcher };

		void* QueryInterface(std::uint32_t a_id)
		{
			switch (a_id) {
			case kInterface_Scaleform: return const_cast<ScaleformInterface*>(&g_scaleformInterface);
			case kInterface_Papyrus: return const_cast<PapyrusInterface*>(&g_papyrusInterface);
			case kInterface_Serialization: return serialization::Interface();
			case kInterface_Task: return const_cast<TaskInterface*>(&g_taskInterface);
			case kInterface_Messaging: return const_cast<MessagingInterface*>(&g_messagingInterface);
			default:
				if (g_log) g_log("PLUGIN_API unknown QueryInterface %u (plugin handle=%u)", a_id, g_current);
				return nullptr;
			}
		}

		PluginHandle  GetPluginHandle() { return g_current; }
		std::uint32_t GetReleaseIndex() { return kReleaseIndex; }

		const SKSEInterface g_skse{ kSkseVersion, kRuntimeVersion, 0, 0, &QueryInterface, &GetPluginHandle, &GetReleaseIndex };

		// ---- メッセージ用の割り込み(SKSE 1.7.3 と同じ場所)----
		// 元の関数は __thiscall(ecx = this)。__fastcall で受けると、ecx が第 1 引数、edx が第 2 引数(使わない)、残りはスタックになる。

		// DataHandler::LoadScripts(0x0043D100)の呼び出し(0x00699100 + 0x280)。データの読み込みの直後に kDataLoaded。
		std::uint32_t __fastcall LoadScripts_Hook(void* a_self, void*)
		{
			const std::uint32_t result = (reinterpret_cast<Dummy*>(a_self)->*MemberFn<std::uint32_t (Dummy::*)()>(0x0043D100))();
			Dispatch(kDataLoaded, nullptr, 0);
			return result;
		}

		// BGSSaveLoadManager のセーブ(0x00679200)の呼び出し(0x006814D0 + 0x1E2)。セーブの直前に kSaveGame(データはセーブの名前)。
		// セーブの名前は、この間だけ co-save の名前にする(.skse は、セーブの途中の Papyrus の保存の直後に書く。SKSE 1.7.3 と同じ)。
		void __fastcall SaveGame_Hook(void* a_self, void*, const char* a_name)
		{
			serialization::SetSaveName(a_name ? a_name : "");
			Dispatch(kSaveGame, const_cast<char*>(a_name), a_name ? static_cast<std::uint32_t>(std::strlen(a_name)) : 0);
			(reinterpret_cast<Dummy*>(a_self)->*MemberFn<void (Dummy::*)(const char*)>(0x00679200))(a_name);
			serialization::SetSaveName({});
		}

		// BGSSaveLoadManager のロード(0x0067B720)の呼び出し(0x006821C0 + 0xB5)。前に kPreLoadGame、後に kPostLoadGame(データは成否)。
		// .skse は、ロードの途中の Papyrus の読み込みの直後に読む(SKSE 1.7.3 と同じ)。
		bool __fastcall LoadGame_Hook(void* a_self, void*, const char* a_name, bool a_unk)
		{
			serialization::SetSaveName(a_name ? a_name : "");
			Dispatch(kPreLoadGame, const_cast<char*>(a_name), a_name ? static_cast<std::uint32_t>(std::strlen(a_name)) : 0);
			const bool result = (reinterpret_cast<Dummy*>(a_self)->*MemberFn<bool (Dummy::*)(const char*, bool)>(0x0067B720))(a_name, a_unk);
			Dispatch(kPostLoadGame, reinterpret_cast<void*>(static_cast<std::uintptr_t>(result ? 1 : 0)), 1);
			serialization::SetSaveName({});
			return result;
		}

		// TESQuest のニューゲームの処理(0x00575A20)の呼び出し(0x00876710 + 0x57)。後に kNewGame(データはそのクエスト)。
		// その前に、保存データを初期化させる(同じ起動の中で、前のゲームの登録を持ち越さないように。SE 版と同じ)。
		std::uint8_t __fastcall NewGame_Hook(void* a_self, void*, std::uint8_t* a_unk1, std::uint8_t a_unk2)
		{
			serialization::Revert();
			const std::uint8_t result = (reinterpret_cast<Dummy*>(a_self)->*MemberFn<std::uint8_t (Dummy::*)(std::uint8_t*, std::uint8_t)>(0x00575A20))(a_unk1, a_unk2);
			Dispatch(kNewGame, a_self, sizeof(void*));
			return result;
		}

		// セーブの削除(0x00680350、__stdcall)の呼び出し(0x00677600 + 0x10 と、上書きセーブの 0x00677890 + 0x73)。前に kDeleteGame。
		// セーブが消えたら、同じ名前の .skse も消す。
		void __stdcall DeleteSavegame_Hook(const char* a_name, std::uint32_t a_unk)
		{
			std::string name = a_name ? a_name : "";
			Dispatch(kDeleteGame, name.data(), static_cast<std::uint32_t>(name.size()));
			reinterpret_cast<void (__stdcall*)(const char*, std::uint32_t)>(0x00680350)(a_name, a_unk);
			serialization::DeleteSave(name);
		}

		// ---- co-save 用の割り込み(SKSE 1.7.3 の Hooks_Papyrus.cpp と同じ場所。SkyrimVM の関数、__thiscall)----
		// Papyrus のデータの初期化(0x008D5DF0)。ロードの前(0x008D6990 + 0x17)と、スクリプトの読み直し(0x008D6D00 + 0x116)。
		bool __fastcall RevertGlobalData_Hook(void* a_self, void*)
		{
			const bool result = (reinterpret_cast<Dummy*>(a_self)->*MemberFn<bool (Dummy::*)()>(0x008D5DF0))();
			serialization::Revert();
			return result;
		}

		// Papyrus のデータの保存(0x008CD8F0)の呼び出し(0x008D3750 + 0x101)。直後に .skse を書く。
		bool __fastcall SaveGlobalData_Hook(void* a_self, void*, void* a_handleReaderWriter, void* a_storage)
		{
			const bool result = (reinterpret_cast<Dummy*>(a_self)->*MemberFn<bool (Dummy::*)(void*, void*)>(0x008CD8F0))(a_handleReaderWriter, a_storage);
			serialization::Save();
			return result;
		}

		// Papyrus のデータの読み込み(0x008D3DB0)の呼び出し(0x008D69C0 + 0x1B9)。直後に .skse を読む。
		bool __fastcall LoadGlobalData_Hook(void* a_self, void*, void* a_handleReaderWriter, void* a_storage)
		{
			const bool result = (reinterpret_cast<Dummy*>(a_self)->*MemberFn<bool (Dummy::*)(void*, void*)>(0x008D3DB0))(a_handleReaderWriter, a_storage);
			serialization::Load();
			return result;
		}

		// フォームが消えたときの Papyrus の後始末(0x008D4C40)の呼び出し(0x008D6550 + 0x2A)。直後にプラグインへ知らせる。
		void __fastcall OnFormDelete_Hook(void* a_self, void*, std::uint64_t a_handle)
		{
			(reinterpret_cast<Dummy*>(a_self)->*MemberFn<void (Dummy::*)(std::uint64_t)>(0x008D4C40))(a_handle);
			for (const auto fn : g_formDelete) fn(a_handle);
			serialization::FormDeleted(a_handle);
		}

		void InstallMessageHooks()
		{
			bool ok = true;
			ok &= hook::WriteCall(0x00699100 + 0x0280, 0x0043D100, reinterpret_cast<std::uintptr_t>(&LoadScripts_Hook), "PLUGIN_DATA_LOADED_HOOK", g_log);
			ok &= hook::WriteCall(0x006814D0 + 0x01E2, 0x00679200, reinterpret_cast<std::uintptr_t>(&SaveGame_Hook), "PLUGIN_SAVE_GAME_HOOK", g_log);
			ok &= hook::WriteCall(0x006821C0 + 0x00B5, 0x0067B720, reinterpret_cast<std::uintptr_t>(&LoadGame_Hook), "PLUGIN_LOAD_GAME_HOOK", g_log);
			ok &= hook::WriteCall(0x00876710 + 0x0057, 0x00575A20, reinterpret_cast<std::uintptr_t>(&NewGame_Hook), "PLUGIN_NEW_GAME_HOOK", g_log);
			ok &= hook::WriteCall(0x00677600 + 0x0010, 0x00680350, reinterpret_cast<std::uintptr_t>(&DeleteSavegame_Hook), "PLUGIN_DELETE_GAME_HOOK", g_log);
			ok &= hook::WriteCall(0x00677890 + 0x0073, 0x00680350, reinterpret_cast<std::uintptr_t>(&DeleteSavegame_Hook), "PLUGIN_DELETE_GAME_HOOK2", g_log);
			g_log("PLUGIN_MESSAGE_HOOKS=%s", ok ? "PASS" : "FAIL");

			bool cosave = true;
			cosave &= hook::WriteCall(0x008D6990 + 0x0017, 0x008D5DF0, reinterpret_cast<std::uintptr_t>(&RevertGlobalData_Hook), "PLUGIN_COSAVE_REVERT_HOOK", g_log);
			cosave &= hook::WriteCall(0x008D6D00 + 0x0116, 0x008D5DF0, reinterpret_cast<std::uintptr_t>(&RevertGlobalData_Hook), "PLUGIN_COSAVE_REVERT_HOOK2", g_log);
			cosave &= hook::WriteCall(0x008D3750 + 0x0101, 0x008CD8F0, reinterpret_cast<std::uintptr_t>(&SaveGlobalData_Hook), "PLUGIN_COSAVE_SAVE_HOOK", g_log);
			cosave &= hook::WriteCall(0x008D69C0 + 0x01B9, 0x008D3DB0, reinterpret_cast<std::uintptr_t>(&LoadGlobalData_Hook), "PLUGIN_COSAVE_LOAD_HOOK", g_log);
			cosave &= hook::WriteCall(0x008D6550 + 0x002A, 0x008D4C40, reinterpret_cast<std::uintptr_t>(&OnFormDelete_Hook), "PLUGIN_FORM_DELETE_HOOK", g_log);
			g_log("PLUGIN_COSAVE_HOOKS=%s", cosave ? "PASS" : "FAIL");
		}

		// ---- 読み込み ----
		std::string Utf8(const std::wstring& a_text)
		{
			if (a_text.empty()) return {};
			const int   n = WideCharToMultiByte(CP_UTF8, 0, a_text.c_str(), static_cast<int>(a_text.size()), nullptr, 0, nullptr, nullptr);
			std::string out(static_cast<std::size_t>(n > 0 ? n : 0), '\0');
			if (n > 0) WideCharToMultiByte(CP_UTF8, 0, a_text.c_str(), static_cast<int>(a_text.size()), out.data(), n, nullptr, nullptr);
			return out;
		}

		// a_dir の中の *.dll のフルパスを、名前の順に並べて返す。
		std::vector<std::wstring> ListDlls(const std::wstring& a_dir)
		{
			std::vector<std::wstring> out;
			WIN32_FIND_DATAW          fd{};
			HANDLE                    h = FindFirstFileW((a_dir + L"\\*.dll").c_str(), &fd);
			if (h == INVALID_HANDLE_VALUE) return out;
			do {
				if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
				// 「*.dll」は、短い名前の一致で「.dll_」などの拡張子も拾うことがある。拡張子が .dll のものだけにする。
				const std::wstring name = fd.cFileName;
				if (name.size() < 4 || _wcsicmp(name.c_str() + name.size() - 4, L".dll") != 0) continue;
				out.push_back(a_dir + L"\\" + name);
			} while (FindNextFileW(h, &fd));
			FindClose(h);
			std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
			return out;
		}

		// プラグインの関数を、例外を捕まえて呼ぶ。戻り値: 1 = 真、0 = 偽、-1 = 例外。
		int CallQuery(QueryFn a_fn, PluginInfo* a_info)
		{
			__try {
				return a_fn(&g_skse, a_info) ? 1 : 0;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return -1;
			}
		}

		int CallLoad(LoadFn a_fn)
		{
			__try {
				return a_fn(&g_skse) ? 1 : 0;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return -1;
			}
		}

		void LoadOne(const std::wstring& a_path)
		{
			Plugin p;
			const std::wstring fileName = a_path.substr(a_path.find_last_of(L'\\') + 1);
			p.file = Utf8(fileName);
			for (const auto& [name, reason] : g_skipped) {
				if (_wcsicmp(name.c_str(), fileName.c_str()) != 0) continue;
				g_log("PLUGIN file=%s status=skipped (%s)", p.file.c_str(), reason.c_str());
				return;
			}
			p.module = LoadLibraryW(a_path.c_str());
			if (!p.module) {
				g_log("PLUGIN file=%s status=FAILED (LoadLibrary error %lu)", p.file.c_str(), GetLastError());
				return;
			}

			const auto query = reinterpret_cast<QueryFn>(GetProcAddress(p.module, "SKSEPlugin_Query"));
			const auto load = reinterpret_cast<LoadFn>(GetProcAddress(p.module, "SKSEPlugin_Load"));

			g_current = static_cast<PluginHandle>(g_plugins.size() + 1);
			const char* status = nullptr;
			bool        keepLoaded = false;  // 途中まで実行したプラグインは、割り込みが残っているかもしれないので外さない
			if (!query || !load) {
				status = "not an SKSE plugin";
			} else {
				int r = CallQuery(query, &p.info);
				if (r < 0) { status = "disabled: exception in SKSEPlugin_Query"; keepLoaded = true; }
				else if (r == 0) status = "reported as incompatible during query";
				else if (!p.info.name) status = "disabled: no name specified";
				if (!status) {
					// SKSEPlugin_Load が失敗したときは、その中での登録を取り消し、DLL は解放しない(SE 版と同じ。解放ずみのコードを呼ばないように)。
					std::size_t scaleformBefore = 0, papyrusBefore = 0;
					{
						std::lock_guard l(g_mutex);
						scaleformBefore = g_scaleform.size();
						papyrusBefore = g_papyrus.size();
					}
					r = CallLoad(load);
					if (r < 0) status = "disabled: exception in SKSEPlugin_Load";
					else if (r == 0) status = "reported as incompatible during load";
					if (status) {
						keepLoaded = true;
						std::lock_guard l(g_mutex);
						for (auto& list : g_listeners) std::erase_if(list, [](const Listener& a_e) { return a_e.listener == g_current; });
						// 失敗したプラグインを送り元に名指しした登録を外す(送り元の指定なしの登録は、同じハンドルを使う次のプラグインのために残す)
						if (g_current < g_listeners.size()) std::erase_if(g_listeners[g_current], [](const Listener& a_e) { return !a_e.anySender; });
						if (g_scaleform.size() > scaleformBefore) g_scaleform.resize(scaleformBefore);
						if (g_papyrus.size() > papyrusBefore) g_papyrus.resize(papyrusBefore);
						serialization::Forget(g_current);
						g_log("PLUGIN file=%s note: registrations made during SKSEPlugin_Load were removed; the DLL stays loaded", p.file.c_str());
					}
				}
			}

			if (!status) {
				g_log("PLUGIN file=%s name=%s version=%08X handle=%u status=loaded", p.file.c_str(), p.info.name, p.info.version, g_current);
				std::lock_guard l(g_mutex);
				g_plugins.push_back(std::move(p));
			} else {
				g_log("PLUGIN file=%s name=%s status=%s", p.file.c_str(), p.info.name ? p.info.name : "-", status);
				if (!keepLoaded) FreeLibrary(p.module);
			}
		}
	}

	void LoadAll(void (*a_log)(const char*, ...))
	{
		g_log = a_log;

		// 切り分け用: ログのフォルダ(<Documents>\My Games\Skyrim\Skyshim)に noplugins.txt を置くか、
		// 環境変数 SKYSHIM_NO_PLUGINS を設定すると、読み込まない。
		wchar_t docs[MAX_PATH]{};
		std::filesystem::path myGames;
		if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs))) myGames = std::filesystem::path(docs) / L"My Games" / L"Skyrim";
		std::error_code ec;
		const bool offFile = !myGames.empty() && std::filesystem::exists(myGames / L"Skyshim" / L"noplugins.txt", ec);
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_PLUGINS", nullptr, 0) != 0;

		std::vector<std::wstring> files;
		if (offFile || offEnv) {
			a_log("PLUGINS=off (noplugins.txt=%d SKYSHIM_NO_PLUGINS=%d)", offFile ? 1 : 0, offEnv ? 1 : 0);
		} else {
			// 探すフォルダ: <ゲーム>\Data\SKSE\Plugins と、環境変数 SKYSHIM_PLUGIN_DIR(MO2 を使わない確認用)。
			wchar_t exe[MAX_PATH]{};
			GetModuleFileNameW(nullptr, exe, MAX_PATH);
			std::vector<std::wstring> dirs{ (std::filesystem::path(exe).parent_path() / L"Data" / L"SKSE" / L"Plugins").wstring() };
			wchar_t extra[MAX_PATH]{};
			if (GetEnvironmentVariableW(L"SKYSHIM_PLUGIN_DIR", extra, MAX_PATH)) dirs.push_back(extra);

			for (const auto& dir : dirs) {
				const auto found = ListDlls(dir);
				a_log("PLUGIN_DIR=%s dlls=%u", Utf8(dir).c_str(), static_cast<unsigned>(found.size()));
				files.insert(files.end(), found.begin(), found.end());
			}
		}
		// プラグインは、ログを <Documents>\My Games\Skyrim\SKSE に書く。SKSE が作るフォルダなので、代わりに作っておく。
		if (!files.empty() && !myGames.empty()) std::filesystem::create_directories(myGames / L"SKSE", ec);

		// メッセージ用と co-save 用の割り込みは、プラグインより先に設置する(SKSE と同じ順。プラグインが同じ場所に割り込んでも、つながるようにする)。
		// DLL が無くても設置する(co-save に Skyshim 自身のイベントの登録を保存するため)。
		serialization::Init(a_log, kSkseVersion, kRuntimeVersion);
		g_listeners.resize(files.size() + 1);  // 0 = SKSE 自身、1.. = プラグイン(読み込む前に数だけ確保する)
		InstallMessageHooks();

		g_loading = true;
		for (const auto& f : files) LoadOne(f);
		g_loading = false;
		g_current = 0;
		a_log("PLUGINS_LOADED=%u of %u (reported SKSE %08X, runtime %08X)", static_cast<unsigned>(g_plugins.size()), static_cast<unsigned>(files.size()), kSkseVersion, kRuntimeVersion);

		Dispatch(kPostLoad, nullptr, 0);
		Dispatch(kPostPostLoad, nullptr, 0);
	}

	void AddInternalListener(InternalListener a_listener)
	{
		if (a_listener) g_internal.push_back(a_listener);
	}

	void AddFormDeleteListener(FormDeleteListener a_listener)
	{
		if (a_listener) g_formDelete.push_back(a_listener);
	}

	void SetSkipped(const wchar_t* a_file, const char* a_reason)
	{
		g_skipped.emplace_back(a_file, a_reason);
	}

	void NotifyInputLoaded()
	{
		Dispatch(kInputLoaded, nullptr, 0);
	}

	void OnPapyrusRegister(VMClassRegistry* a_registry)
	{
		std::vector<PapyrusCallback> callbacks;
		{
			std::lock_guard l(g_mutex);
			g_registry = a_registry;
			callbacks = g_papyrus;
		}
		for (const auto cb : callbacks) cb(a_registry);
		if (!callbacks.empty() && g_log) g_log("PLUGIN_PAPYRUS callbacks=%u", static_cast<unsigned>(callbacks.size()));
	}

	void OnScaleformInject(GFxMovieView* a_view, GFxValue& a_plugins)
	{
		std::vector<ScaleformPlugin> list;
		{
			std::lock_guard l(g_mutex);
			list = g_scaleform;
		}
		for (const auto& s : list) {
			GFxValue obj;
			a_view->CreateObject(&obj);
			s.callback(a_view, &obj);
			a_plugins.SetMember(s.name.c_str(), &obj);
		}
	}

	std::int32_t PluginVersion(const char* a_name)
	{
		const PluginHandle h = Lookup(a_name);
		if (h == kInvalidHandle || h == 0 || h > g_plugins.size()) return -1;
		return static_cast<std::int32_t>(g_plugins[h - 1].info.version);
	}

	void NotifyModEvent(const std::string& a_event, const std::string& a_str, float a_num, TESForm* a_sender)
	{
		// EventDispatcher の配置: +0x08 受け口の配列、+0x14 追加待ちの配列(tArray は、並び、容量、個数の順)。
		auto* const dispatcher = g_eventDispatchers[0];
		const auto  sinks = reinterpret_cast<const tArray<void*>*>(dispatcher + 0x08)->count;
		const auto  pending = reinterpret_cast<const tArray<void*>*>(dispatcher + 0x14)->count;
		if (!sinks && !pending) return;

		// SKSE の SKSEModCallbackEvent と同じ配置。
		struct ModCallbackEvent
		{
			BSFixedString eventName;
			BSFixedString strArg;
			float         numArg;
			TESForm*      sender;
		};
		ModCallbackEvent ev{ BSFixedString(a_event.c_str()), BSFixedString(a_str.c_str()), a_num, a_sender };
		(reinterpret_cast<Dummy*>(dispatcher)->*MemberFn<void (Dummy::*)(void*)>(0x006EBC10))(&ev);  // EventDispatcher::SendEvent_Internal
		ev.eventName.Release();
		ev.strArg.Release();
	}
}
