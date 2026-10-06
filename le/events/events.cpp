// Papyrus のイベント(ModEvent、メニューの開閉、キー)の登録と配信(Skyrim LE)。
// 登録: フォームのハンドル(IObjectHandlePolicy::Create)を控え、AddRef する。配信: VMClassRegistry::QueueEvent に、引数を詰める
// IFunctionArguments を渡す(SKSE 1.7.3 の PapyrusEvents.cpp と同じ)。受け口の登録は PlayerControls の構築の直後(Hooks_Event.cpp と同じ場所)。
#include "events.h"
#include "../game/ui.h"
#include "../game/vm.h"
#include "../hook.h"
#include "../plugins/plugin_host.h"
#include "../plugins/serialization.h"

#include <map>
#include <mutex>
#include <set>
#include <vector>

namespace skyshim::le::events
{
	using namespace skyshim::le::game;

	namespace
	{
		void (*g_log)(const char*, ...) = nullptr;

		// ---- Papyrus へのイベントの引数(文字列、整数、浮動小数、フォームの並びを詰める)----
		struct Arg
		{
			enum Kind { kString, kInt, kFloat, kForm } kind;
			std::string s;
			SInt32      i = 0;
			float       f = 0;
			TESForm*    form = nullptr;
		};
		class Args : public IFunctionArguments
		{
		public:
			std::vector<Arg> values;
			bool Copy(Output* a_dst) override
			{
				auto* registry = ClassRegistry();
				if (!registry || !a_dst->Resize(static_cast<UInt32>(values.size()))) return false;
				for (UInt32 n = 0; n < values.size(); ++n) {
					auto* v = a_dst->Get(n);
					if (!v) return false;
					switch (values[n].kind) {
					case Arg::kString: v->SetString(values[n].s.c_str()); break;
					case Arg::kInt: v->SetInt(values[n].i); break;
					case Arg::kFloat: v->SetFloat(values[n].f); break;
					case Arg::kForm: PackForm(v, values[n].form, registry); break;
					}
				}
				return true;
			}

		private:
			// フォームをハンドル経由で識別子にする(papyrus/native.h の PackHandle と同じ)。
			static void PackForm(VMValue* a_dst, TESForm* a_form, VMClassRegistry* a_registry)
			{
				a_dst->SetNone();
				if (!a_form) return;
				VMClassInfo* classInfo = nullptr;
				if (a_registry->GetFormTypeClass(TESForm::kTypeID, &classInfo) && classInfo) classInfo->Release();
				if (!classInfo) return;
				auto*         policy = a_registry->GetHandlePolicy();
				const UInt64  handle = policy->Create(TESForm::kTypeID, a_form);
				VMIdentifier* identifier = nullptr;
				if (!a_registry->Unk_1A(handle, classInfo->name.data, &identifier)) {
					if (a_registry->Unk_13(&classInfo->name, &identifier) && identifier) {
						UInt32       unk = 0;
						VMClassInfo* type = identifier->m_type;
						if (type) type->AddRef();
						if (type && a_registry->Unk_0D(&type->name, &unk)) {
							const UInt64 h = policy->Create(TESForm::kTypeID, a_form);
							if (policy->IsType(unk, h) || h == policy->GetInvalidHandle()) a_registry->GetObjectBindPolicy()->BindObject(&identifier, h);
						}
						if (type) type->Release();
					}
				}
				if (identifier) {
					VMValue temp;
					temp.SetIdentifierType(classInfo);
					a_dst->CopyFrom(&temp);
					a_dst->SetIdentifier(&identifier);
					if (!identifier->DecrementLock()) identifier->Destroy();
				}
			}
		};

		void Queue(UInt64 a_handle, const std::string& a_event, std::vector<Arg> a_args)
		{
			auto* registry = ClassRegistry();
			if (!registry) return;
			Args args;
			args.values = std::move(a_args);
			BSFixedString name(a_event.c_str());
			registry->QueueEvent(a_handle, &name, &args);
			name.Release();
		}

		// ---- 登録簿(鍵 → ハンドルの集合)。AddRef / Release は SKSE と同じ ----
		std::mutex g_mutex;

		UInt64 HandleOf(TESForm* a_form)
		{
			auto* policy = ObjectHandlePolicy();
			return (policy && a_form) ? policy->Create(a_form->GetFormType(), a_form) : 0;
		}

		template <class Key, class Param = int>
		class Registry
		{
		public:
			struct Entry { Param param; };

			void Register(const Key& a_key, TESForm* a_form, Param a_param = Param{})
			{
				const UInt64 h = HandleOf(a_form);
				if (!h) return;
				std::lock_guard l(g_mutex);
				auto& m = _map[a_key];
				if (m.find(h) == m.end()) ObjectHandlePolicy()->AddRef(h);
				m[h] = Entry{ a_param };
			}
			void Unregister(const Key& a_key, TESForm* a_form)
			{
				const UInt64 h = HandleOf(a_form);
				if (!h) return;
				std::lock_guard l(g_mutex);
				auto it = _map.find(a_key);
				if (it != _map.end() && it->second.erase(h)) ObjectHandlePolicy()->Release(h);
			}
			void UnregisterAll(TESForm* a_form)
			{
				const UInt64 h = HandleOf(a_form);
				if (!h) return;
				std::lock_guard l(g_mutex);
				for (auto& [k, m] : _map)
					if (m.erase(h)) ObjectHandlePolicy()->Release(h);
			}
			std::vector<std::pair<UInt64, Param>> Snapshot(const Key& a_key)
			{
				std::lock_guard l(g_mutex);
				std::vector<std::pair<UInt64, Param>> out;
				auto it = _map.find(a_key);
				if (it != _map.end())
					for (auto& [h, e] : it->second) out.emplace_back(h, e.param);
				return out;
			}

			// ---- co-save 用 ----
			// 全部の登録(鍵ごと)。
			std::vector<std::pair<Key, std::vector<std::pair<UInt64, Param>>>> All()
			{
				std::lock_guard l(g_mutex);
				std::vector<std::pair<Key, std::vector<std::pair<UInt64, Param>>>> out;
				for (auto& [k, m] : _map) {
					if (m.empty()) continue;
					auto& list = out.emplace_back(k, std::vector<std::pair<UInt64, Param>>{}).second;
					for (auto& [h, e] : m) list.emplace_back(h, e.param);
				}
				return out;
			}
			bool Empty()
			{
				std::lock_guard l(g_mutex);
				for (auto& [k, m] : _map)
					if (!m.empty()) return false;
				return true;
			}
			// 全部消す。登録ごとの保持を解放する(SKSE の RegistrationSet の Clear と同じ)。
			void Clear()
			{
				std::vector<UInt64> held;
				{
					std::lock_guard l(g_mutex);
					for (auto& [k, m] : _map)
						for (auto& [h, e] : m) held.push_back(h);
					_map.clear();
				}
				if (auto* policy = ObjectHandlePolicy())
					for (const auto h : held) policy->Release(h);
			}
			// 保存してあった登録を戻す(ハンドルのまま。新しく加えたときだけ保持する)。
			void Restore(const Key& a_key, UInt64 a_handle, Param a_param)
			{
				if (!a_handle) return;
				std::lock_guard l(g_mutex);
				auto& m = _map[a_key];
				if (m.find(a_handle) == m.end()) ObjectHandlePolicy()->AddRef(a_handle);
				m[a_handle] = Entry{ a_param };
			}
			// このハンドルの登録を全部消す(フォームが消えたとき。SKSE の OnFormDelete_Hook の UnregisterAll と同じ)。
			void UnregisterHandle(UInt64 a_handle)
			{
				std::lock_guard l(g_mutex);
				for (auto& [k, m] : _map)
					if (m.erase(a_handle)) ObjectHandlePolicy()->Release(a_handle);
			}

		private:
			std::map<Key, std::map<UInt64, Entry>> _map;
		};

		Registry<std::string, std::string> g_modEvents;  // イベント名 → (ハンドル → 呼び出す関数名)
		Registry<std::string>              g_menus;      // メニュー名 → ハンドル
		Registry<std::int32_t>             g_keys;       // キー番号 → ハンドル

		// ---- co-save(セーブへの保存)----
		// 登録を、co-save の SKSE 本体の領域(識別番号 0)に保存し、ロードで戻す。ロードとニューゲームの前に消す。
		// 記録の形式は SE 版と同じ Skyshim 専用(種類名 'SKMR'、'SKKR'、'SKME'、版 1。docs\PROBLEMS.md の問題 52)。
		// SKSE 1.7.3 が書いた .skse の 'MENR' などは、形式が違うので読まない。
		constexpr std::uint32_t Tag(char a, char b, char c, char d) { return (std::uint32_t(a) << 24) | (std::uint32_t(b) << 16) | (std::uint32_t(c) << 8) | std::uint32_t(d); }
		constexpr std::uint32_t kRecMenus = Tag('S', 'K', 'M', 'R'), kRecKeys = Tag('S', 'K', 'K', 'R'), kRecModEvents = Tag('S', 'K', 'M', 'E');
		constexpr std::uint32_t kRecVersion = 1;

		void Put(std::vector<std::uint8_t>& a_out, const void* a_data, std::size_t a_size)
		{
			const auto* p = static_cast<const std::uint8_t*>(a_data);
			a_out.insert(a_out.end(), p, p + a_size);
		}
		template <class T>
		void PutValue(std::vector<std::uint8_t>& a_out, T a_value) { Put(a_out, &a_value, sizeof(a_value)); }
		void PutString(std::vector<std::uint8_t>& a_out, const std::string& a_text)
		{
			PutValue(a_out, static_cast<std::uint16_t>(a_text.size()));
			Put(a_out, a_text.data(), a_text.size());
		}

		template <class T>
		bool GetValue(T& a_value) { return plugins::serialization::ReadCoreData(&a_value, sizeof(a_value)) == sizeof(a_value); }
		bool GetString(std::string& a_text)
		{
			std::uint16_t len = 0;
			if (!GetValue(len)) return false;
			a_text.resize(len);
			return plugins::serialization::ReadCoreData(a_text.data(), len) == len;
		}
		// ロード順が変わっていれば直す。元の esp が無くなっていれば 0(その登録は捨てる)。
		bool GetHandle(std::uint64_t& a_handle)
		{
			std::uint64_t saved = 0;
			if (!GetValue(saved)) return false;
			if (!plugins::serialization::ResolveSavedHandle(saved, &a_handle)) a_handle = 0;
			return true;
		}

		bool CoreHasData() { return !g_menus.Empty() || !g_keys.Empty() || !g_modEvents.Empty(); }

		void CoreRevert()
		{
			g_menus.Clear();
			g_keys.Clear();
			g_modEvents.Clear();
		}

		void CoreSave()
		{
			std::vector<std::uint8_t> buf;
			const auto menus = g_menus.All();
			PutValue(buf, static_cast<std::uint32_t>(menus.size()));
			for (const auto& [name, regs] : menus) {
				PutString(buf, name);
				PutValue(buf, static_cast<std::uint32_t>(regs.size()));
				for (const auto& r : regs) PutValue(buf, static_cast<std::uint64_t>(r.first));
			}
			plugins::serialization::WriteCoreRecord(kRecMenus, kRecVersion, buf.data(), static_cast<std::uint32_t>(buf.size()));

			buf.clear();
			const auto keys = g_keys.All();
			PutValue(buf, static_cast<std::uint32_t>(keys.size()));
			for (const auto& [key, regs] : keys) {
				PutValue(buf, key);
				PutValue(buf, static_cast<std::uint32_t>(regs.size()));
				for (const auto& r : regs) PutValue(buf, static_cast<std::uint64_t>(r.first));
			}
			plugins::serialization::WriteCoreRecord(kRecKeys, kRecVersion, buf.data(), static_cast<std::uint32_t>(buf.size()));

			buf.clear();
			const auto mods = g_modEvents.All();
			PutValue(buf, static_cast<std::uint32_t>(mods.size()));
			for (const auto& [name, regs] : mods) {
				PutString(buf, name);
				PutValue(buf, static_cast<std::uint32_t>(regs.size()));
				for (const auto& r : regs) {
					PutValue(buf, static_cast<std::uint64_t>(r.first));
					PutString(buf, r.second);
				}
			}
			plugins::serialization::WriteCoreRecord(kRecModEvents, kRecVersion, buf.data(), static_cast<std::uint32_t>(buf.size()));
			if (g_log) g_log("EVENT_REGS_SAVED menus=%u keys=%u modevents=%u", static_cast<unsigned>(menus.size()), static_cast<unsigned>(keys.size()), static_cast<unsigned>(mods.size()));
		}

		void CoreLoad(std::uint32_t a_type, std::uint32_t a_version, std::uint32_t)
		{
			if (a_version != kRecVersion || (a_type != kRecMenus && a_type != kRecKeys && a_type != kRecModEvents)) return;
			std::uint32_t count = 0, restored = 0;
			if (!GetValue(count)) return;
			for (std::uint32_t i = 0; i < count; ++i) {
				std::string  name;
				std::int32_t key = 0;
				if (a_type == kRecKeys ? !GetValue(key) : !GetString(name)) return;
				std::uint32_t n = 0;
				if (!GetValue(n)) return;
				for (std::uint32_t j = 0; j < n; ++j) {
					std::uint64_t h = 0;
					if (!GetHandle(h)) return;
					if (a_type == kRecModEvents) {
						std::string callback;
						if (!GetString(callback)) return;
						if (h && !callback.empty()) { g_modEvents.Restore(name, h, callback); ++restored; }
					} else if (h) {
						if (a_type == kRecMenus) g_menus.Restore(name, h, 0);
						else g_keys.Restore(key, h, 0);
						++restored;
					}
				}
			}
			if (g_log) g_log("EVENT_REGS_LOADED %s restored=%u", a_type == kRecMenus ? "menus" : (a_type == kRecKeys ? "keys" : "modevents"), restored);
		}

		void OnFormDelete(std::uint64_t a_handle)
		{
			g_menus.UnregisterHandle(a_handle);
			g_keys.UnregisterHandle(a_handle);
			g_modEvents.UnregisterHandle(a_handle);
		}

		// ---- キー番号(SKSE の InputMap): キーボード 0〜255、マウス 256〜265、ゲームパッド 266〜281 ----
		constexpr std::int32_t kMouseOffset = 256, kGamepadOffset = 266, kMaxKeycode = 282;
		constexpr UInt32 kPadMasks[16] = { 0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080, 0x0100, 0x0200, 0x1000, 0x2000, 0x4000, 0x8000, 0x0009, 0x000A };

		std::int32_t KeycodeOf(UInt32 a_device, UInt32 a_id)
		{
			switch (a_device) {
			case kDeviceType_Keyboard: return a_id < 256 ? static_cast<std::int32_t>(a_id) : -1;
			case kDeviceType_Mouse: return a_id < 10 ? kMouseOffset + static_cast<std::int32_t>(a_id) : -1;
			case kDeviceType_Gamepad:
				for (std::int32_t i = 0; i < 16; ++i)
					if (kPadMasks[i] == a_id) return kGamepadOffset + i;
				return -1;
			default: return -1;
			}
		}
		bool DeviceAndId(std::int32_t a_keycode, UInt32& a_device, UInt32& a_id)
		{
			if (a_keycode < 0 || a_keycode >= kMaxKeycode) return false;
			if (a_keycode < kMouseOffset) { a_device = kDeviceType_Keyboard; a_id = static_cast<UInt32>(a_keycode); }
			else if (a_keycode < kGamepadOffset) { a_device = kDeviceType_Mouse; a_id = static_cast<UInt32>(a_keycode - kMouseOffset); }
			else { a_device = kDeviceType_Gamepad; a_id = kPadMasks[a_keycode - kGamepadOffset]; }
			return true;
		}

		// ---- 最後のキーと、割り当て変更 ----
		std::int32_t g_lastKeyDown = 0, g_lastKeyUp = 0;
		std::string  g_lastControlDown, g_lastControlUp;
		// 割り当て待ちの ActionScript のオブジェクト(無ければ Undefined)。終了時に Scaleform のヒープへ触らないよう、解放しない。
		GFxValue& RemapTarget() { static GFxValue* p = new GFxValue(); return *p; }

		void SetRemapMode(bool a_on)
		{
			if (auto* p = PlayerControlsRemapMode()) *p = a_on;
			if (auto* p = MenuControlsRemapMode()) *p = a_on;
		}

		// ---- 受け口 ----
		std::vector<MenuListener> g_menuListeners;  // Skyshim の中の機能の受け口(Install の前に登録が終わる)

		class MenuSink : public EventDispatcher<MenuOpenCloseEvent>::Sink
		{
		public:
			EventResult ReceiveEvent(MenuOpenCloseEvent* a_event, EventDispatcher<MenuOpenCloseEvent>*) override
			{
				if (!a_event || !a_event->menuName.data) return kEvent_Continue;
				for (const auto fn : g_menuListeners) fn(a_event->menuName.data, a_event->opening);
				const std::string menu = a_event->menuName.data;
				for (auto& [h, _] : g_menus.Snapshot(menu))
					Queue(h, a_event->opening ? "OnMenuOpen" : "OnMenuClose", { Arg{ Arg::kString, menu } });
				return kEvent_Continue;
			}
		};

		class InputSink : public EventDispatcher<InputEvent, InputEvent*>::Sink
		{
		public:
			EventResult ReceiveEvent(InputEvent** a_events, EventDispatcher<InputEvent, InputEvent*>* a_dispatcher) override
			{
				if (!a_events) return kEvent_Continue;
				for (auto* e = *a_events; e; e = e->next) {
					if (e->eventType != InputEvent::kEventType_Button) continue;
					auto* b = static_cast<ButtonEvent*>(e);
					const bool down = b->IsDown(), up = b->IsUp();
					if (!down && !up) continue;
					const std::int32_t key = KeycodeOf(b->deviceType, b->keyMask);
					if (key < 0) continue;
					const BSFixedString* control = b->GetControlID();
					const std::string controlName = (control && control->data) ? control->data : "";

					if (down) {
						GFxValue target;
						{
							std::lock_guard l(g_mutex);
							g_lastKeyDown = key;
							g_lastControlDown = controlName;
							// 割り当て待ちなら、そのキーを渡す。SKSE と同じく、ゲームパッドの使用中はゲームパッドの入力だけを受け取る。
							const bool padMode = static_cast<InputEventDispatcher*>(a_dispatcher)->IsGamepadEnabled();
							if (!RemapTarget().IsUndefined() && padMode == (b->deviceType == kDeviceType_Gamepad)) {
								target.TakeFrom(RemapTarget());
							}
						}
						if (!target.IsUndefined()) {
							GFxValue arg(static_cast<double>(key));
							target.Invoke("EndRemapMode", nullptr, &arg, 1);
							SetRemapMode(false);
							continue;
						}
					} else {
						std::lock_guard l(g_mutex);
						g_lastKeyUp = key;
						g_lastControlUp = controlName;
					}

					for (auto& [h, _] : g_keys.Snapshot(key)) {
						if (down) Queue(h, "OnKeyDown", { Arg{ Arg::kInt, {}, key } });
						else Queue(h, "OnKeyUp", { Arg{ Arg::kInt, {}, key }, Arg{ Arg::kFloat, {}, 0, b->timer } });
					}
				}
				return kEvent_Continue;
			}
		};

		MenuSink  g_menuSink;
		InputSink g_inputSink;

		// PlayerControls の構築(0x0069C82F の call)の直後に受け口を登録する(SKSE の Hooks_Event.cpp と同じ)。
		constexpr std::uintptr_t kHookSite = 0x0069C82F;
		std::uintptr_t g_ctorOriginal = 0;

		void* __fastcall PlayerControlsCtorHook(void* a_self, void*)
		{
			void* result = (reinterpret_cast<Dummy*>(a_self)->*MemberFn<void* (Dummy::*)()>(g_ctorOriginal))();
			bool menu = false, input = false;
			if (auto* mm = MenuManager::GetSingleton()) { mm->menuOpenCloseEventDispatcher.AddEventSink(&g_menuSink); menu = true; }
			if (auto* d = TheInputEventDispatcher()) { d->AddEventSink(&g_inputSink); input = true; }
			if (g_log) g_log("EVENT_SINKS_INSTALLED=%s (menu=%d input=%d)", (menu && input) ? "PASS" : "FAIL", menu ? 1 : 0, input ? 1 : 0);
			plugins::NotifyInputLoaded();  // SKSE プラグインへの kInputLoaded(SKSE も同じ場所で送る)
			return result;
		}
	}

	void RegisterModEvent(TESForm* a_form, const std::string& a_event, const std::string& a_callback) { if (!a_event.empty() && !a_callback.empty()) g_modEvents.Register(a_event, a_form, a_callback); }
	void UnregisterModEvent(TESForm* a_form, const std::string& a_event) { g_modEvents.Unregister(a_event, a_form); }
	void UnregisterAllModEvents(TESForm* a_form) { g_modEvents.UnregisterAll(a_form); }
	void SendModEvent(TESForm* a_sender, const std::string& a_event, const std::string& a_str, float a_num)
	{
		if (a_event.empty()) return;
		for (auto& [h, callback] : g_modEvents.Snapshot(a_event))
			Queue(h, callback, { Arg{ Arg::kString, a_event }, Arg{ Arg::kString, a_str }, Arg{ Arg::kFloat, {}, 0, a_num }, Arg{ Arg::kForm, {}, 0, 0, a_sender } });
		plugins::NotifyModEvent(a_event, a_str, a_num, a_sender);  // SKSE プラグインの受け口へ
	}

	void RegisterMenu(TESForm* a_form, const std::string& a_menu) { if (!a_menu.empty()) g_menus.Register(a_menu, a_form); }
	void UnregisterMenu(TESForm* a_form, const std::string& a_menu) { g_menus.Unregister(a_menu, a_form); }
	void UnregisterAllMenus(TESForm* a_form) { g_menus.UnregisterAll(a_form); }

	void RegisterKey(TESForm* a_form, std::int32_t a_key) { g_keys.Register(a_key, a_form); }
	void UnregisterKey(TESForm* a_form, std::int32_t a_key) { g_keys.Unregister(a_key, a_form); }
	void UnregisterAllKeys(TESForm* a_form) { g_keys.UnregisterAll(a_form); }

	void StartRemap(GFxValue& a_target)
	{
		{
			std::lock_guard l(g_mutex);
			RemapTarget().CopyFrom(a_target);
		}
		SetRemapMode(true);
	}

	std::int32_t LastKeycode(bool a_isDown) { std::lock_guard l(g_mutex); return a_isDown ? g_lastKeyDown : g_lastKeyUp; }
	std::string  LastControl(bool a_isDown) { std::lock_guard l(g_mutex); return a_isDown ? g_lastControlDown : g_lastControlUp; }

	std::int32_t MappedKey(const std::string& a_control, std::int32_t a_device, std::int32_t a_context)
	{
		auto* im = InputManager::GetSingleton();
		if (!im || a_device < 0 || a_device > 2 || a_context < 0 || a_context >= static_cast<std::int32_t>(InputManager::kContextCount)) return -1;
		const UInt32 id = im->GetMappedKey(a_control.c_str(), static_cast<UInt32>(a_device), static_cast<UInt32>(a_context));
		return id == 0xFF ? -1 : KeycodeOf(static_cast<UInt32>(a_device), id);
	}

	std::string MappedControl(std::int32_t a_keycode)
	{
		auto*  im = InputManager::GetSingleton();
		UInt32 device = 0, id = 0;
		if (!im || !DeviceAndId(a_keycode, device, id)) return {};
		const char* name = im->GetMappedControl(id, device, InputManager::kContext_Gameplay);
		return name ? name : "";
	}

	void AddMenuListener(MenuListener a_listener)
	{
		if (a_listener) g_menuListeners.push_back(a_listener);
	}

	bool Install(void (*a_log)(const char*, ...))
	{
		g_log = a_log;
		// 登録の co-save への保存と、フォームの削除での後始末(plugins::LoadAll が設置する割り込みから呼ばれる)。
		plugins::serialization::CoreData core;
		core.hasData = &CoreHasData;
		core.revert = &CoreRevert;
		core.save = &CoreSave;
		core.load = &CoreLoad;
		plugins::serialization::SetCoreData(core);
		plugins::AddFormDeleteListener(&OnFormDelete);
		// 飛び先(PlayerControls のコンストラクタ)は、call の rel32 から読む。
		const auto* p = reinterpret_cast<const unsigned char*>(kHookSite);
		if (p[0] != 0xE8) { a_log("EVENT_HOOK=FAIL (byte at %08X is %02X)", static_cast<unsigned>(kHookSite), p[0]); return false; }
		g_ctorOriginal = kHookSite + 5 + *reinterpret_cast<const std::int32_t*>(p + 1);
		return hook::WriteCall(kHookSite, g_ctorOriginal, reinterpret_cast<std::uintptr_t>(&PlayerControlsCtorHook), "EVENT_HOOK", a_log);
	}
}
