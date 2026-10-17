#include "events.h"

#include "mod_event.h"
#include "../mainthread.h"
#include "../vm_layout.h"
#include "../plugins/plugin_host.h"
#include "../plugins/serialization.h"

#include "RE/Skyrim.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace skyshim::events
{
	namespace
	{
		ModEventRegistry g_modEvents;

		std::mutex g_mutex;
		std::unordered_map<std::string, std::set<std::uint64_t>> g_menus;  // menu name -> object handles
		std::unordered_map<std::int32_t, std::set<std::uint64_t>> g_keys;  // key code  -> object handles

		// Remap mode (MCM key mapping) and last pressed key. Guarded by g_mutex.
		std::shared_ptr<RE::GFxValue>         g_remapTarget;
		std::chrono::steady_clock::time_point g_remapStart;
		// 最後に押した、または離したキーの番号と操作名(SkyUI は skse.GetLastKeycode / GetLastControl で読む)。
		std::int32_t g_lastKeyDown = 0, g_lastKeyUp = 0;
		void (*g_diagLog)(const char*, ...) = nullptr;  // 診断用(SetLog で設定)
		std::string  g_lastControlDown, g_lastControlUp;

		RE::BSScript::IVirtualMachine* VM()
		{
			auto* svm = RE::SkyrimVM::GetSingleton();
			return skyshim::VMImpl(svm);
		}

		// 0 means "no handle" (invalid).
		std::uint64_t HandleFor(RE::VMTypeID a_type, const void* a_object)
		{
			auto* vm = VM();
			if (!vm || !a_object) return 0;
			auto* policy = vm->GetObjectHandlePolicy();
			return policy ? policy->GetHandleForObject(a_type, a_object) : 0;
		}

		// 照準の対象の変化を受け取るオブジェクトと、最後に知らせた対象(毎フレーム比べる)。g_mutex で守る。
		std::set<std::uint64_t> g_crosshair;
		RE::ObjectRefHandle     g_lastCrosshair;
		// いま押されているマウスとゲームパッドのボタン(SKSE のキー番号)。キーボードは、入力の装置の状態を直接読む。
		std::set<std::int32_t> g_pressedButtons;

		template <class... Args>
		void Send(std::uint64_t a_handle, const std::string& a_function, Args&&... a_args)
		{
			if (auto* vm = VM()) vm->SendEvent(a_handle, RE::BSFixedString(a_function.c_str()), RE::MakeFunctionArguments(std::forward<Args>(a_args)...));
		}

		// SKSE のキー番号: キーボード 0〜255、マウス 256〜265(ボタンとホイール)、ゲームパッド 266〜281。
		constexpr std::int32_t kMouseOffset = 256, kGamepadOffset = 266, kMaxKeycode = 282;
		// ゲームパッドのボタン(XInput のビットマスク)を、番号の順に並べた表(LT と RT は、0x9 と 0xA)。
		constexpr std::uint32_t kPadMasks[16] = { 0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080,
			0x0100, 0x0200, 0x1000, 0x2000, 0x4000, 0x8000, 0x0009, 0x000A };

		std::int32_t KeycodeOf(RE::INPUT_DEVICE a_device, std::uint32_t a_id)
		{
			switch (a_device) {
			case RE::INPUT_DEVICE::kKeyboard: return a_id < 256 ? static_cast<std::int32_t>(a_id) : -1;
			case RE::INPUT_DEVICE::kMouse:    return a_id < 10 ? kMouseOffset + static_cast<std::int32_t>(a_id) : -1;
			case RE::INPUT_DEVICE::kGamepad:
				for (std::int32_t i = 0; i < 16; ++i)
					if (kPadMasks[i] == a_id) return kGamepadOffset + i;
				return -1;
			default: return -1;
			}
		}

		// 逆変換(キー番号から、デバイスと ID を求める)。変換できなければ false。
		bool DeviceAndId(std::int32_t a_keycode, RE::INPUT_DEVICE& a_device, std::uint32_t& a_id)
		{
			if (a_keycode < 0 || a_keycode >= kMaxKeycode) return false;
			if (a_keycode < kMouseOffset) {
				a_device = RE::INPUT_DEVICE::kKeyboard;
				a_id = static_cast<std::uint32_t>(a_keycode);
			} else if (a_keycode < kGamepadOffset) {
				a_device = RE::INPUT_DEVICE::kMouse;
				a_id = static_cast<std::uint32_t>(a_keycode - kMouseOffset);
			} else {
				a_device = RE::INPUT_DEVICE::kGamepad;
				a_id = kPadMasks[a_keycode - kGamepadOffset];
			}
			return true;
		}

		std::int32_t KeyCode(const RE::ButtonEvent* a_button) { return KeycodeOf(a_button->GetDevice(), a_button->GetIDCode()); }

		// 押されたキーを記録し、割り当て待ちなら、そのキーを渡す。割り当てを始めた直後の入力は無視する
		// (割り当てを開いた Enter やクリックを、割り当て先と取り違えないため)。
		void OnKeyDownForRemap(std::int32_t a_key, bool a_isGamepad, const std::string& a_control)
		{
			std::shared_ptr<RE::GFxValue> target;
			{
				std::lock_guard l(g_mutex);
				g_lastKeyDown = a_key;
				g_lastControlDown = a_control;
				// SKSE と同じく、ゲームパッドを使っている間は、ゲームパッドの入力だけを、そうでなければ、キーボードとマウスの入力だけを受け取る。
				auto* devices = RE::BSInputDeviceManager::GetSingleton();
				const bool padMode = devices && devices->IsGamepadEnabled();
				if (g_remapTarget && padMode == a_isGamepad && std::chrono::steady_clock::now() - g_remapStart > std::chrono::milliseconds(250))
					target = std::move(g_remapTarget);
			}
			if (target) {
				mainthread::Post([target, a_key] {
					const RE::GFxValue arg(static_cast<double>(a_key));
					target->Invoke("EndRemapMode", nullptr, &arg, 1);
				});
			}
		}

		class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (!a_event) return RE::BSEventNotifyControl::kContinue;
				std::set<std::uint64_t> targets;
				{
					std::lock_guard l(g_mutex);
					if (auto it = g_menus.find(a_event->menuName.c_str()); it != g_menus.end()) targets = it->second;
				}
				// 診断: メニューの開閉の通知が、何件の登録先(Papyrus のオブジェクト)に送られたか(最初の 40 件だけ)。
				static std::atomic<int> s_seen{ 0 };
				if (g_diagLog && s_seen++ < 40) g_diagLog("DIAG_MENU_EVENT %s %s targets=%zu", a_event->menuName.c_str(), a_event->opening ? "open" : "close", targets.size());
				for (auto h : targets) Send(h, a_event->opening ? "OnMenuOpen" : "OnMenuClose", std::string(a_event->menuName.c_str()));
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class InputSink : public RE::BSTEventSink<RE::InputEvent*>
		{
			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				if (!a_event) return RE::BSEventNotifyControl::kContinue;
				for (auto* e = *a_event; e; e = e->next) {
					auto* button = e->AsButtonEvent();
					if (!button || !(button->IsDown() || button->IsUp())) continue;
					const auto key = KeyCode(button);

					// 診断: ボタンの入力が、このシンクに届いているか(最初の数回だけ)。
					// マウス(device=1)は数が多いので除き、キーボードとゲームパッドだけを数える。
					static std::atomic<int> s_seen{ 0 };
					if (g_diagLog && button->IsDown() && button->GetDevice() != RE::INPUT_DEVICE::kMouse && s_seen++ < 80)
						g_diagLog("DIAG_INPUT_BUTTON device=%d idCode=%u key=%d control=%s", static_cast<int>(button->GetDevice()),
							static_cast<unsigned>(button->GetIDCode()), key, button->QUserEvent().c_str() ? button->QUserEvent().c_str() : "");

					if (key < 0) continue;
					if (key >= kMouseOffset) {
						std::lock_guard l(g_mutex);
						if (button->IsDown()) g_pressedButtons.insert(key);
						else g_pressedButtons.erase(key);
					}
					const std::string control = button->QUserEvent().c_str() ? button->QUserEvent().c_str() : "";
					if (button->IsDown()) {
						OnKeyDownForRemap(key, button->GetDevice() == RE::INPUT_DEVICE::kGamepad, control);
					} else {
						std::lock_guard l(g_mutex);
						g_lastKeyUp = key;
						g_lastControlUp = control;
					}
					std::set<std::uint64_t> targets;
					{
						std::lock_guard l(g_mutex);
						if (auto it = g_keys.find(key); it != g_keys.end()) targets = it->second;
					}
					for (auto h : targets) {
						if (button->IsDown()) Send(h, "OnKeyDown", static_cast<std::int32_t>(key));
						else Send(h, "OnKeyUp", static_cast<std::int32_t>(key), static_cast<float>(button->HeldDuration()));
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		MenuSink  g_menuSink;
		InputSink g_inputSink;
	}

	namespace
	{
		// 登録している間、受け取るオブジェクトを VM に保持させる(SKSE の RegistrationSet と同じ。登録 1 つにつき PersistHandle 1 回、
		// 解除と消去で ReleaseHandle 1 回)。保持しないと、セルのアンロードなどでオブジェクトが VM から外れ、登録が残っていても届かない(問題 55)。
		void PersistHandle(std::uint64_t a_handle)
		{
			auto* vm = VM();
			if (auto* policy = vm ? vm->GetObjectHandlePolicy() : nullptr) policy->PersistHandle(a_handle);
		}

		void ReleaseHandle(std::uint64_t a_handle)
		{
			auto* vm = VM();
			if (auto* policy = vm ? vm->GetObjectHandlePolicy() : nullptr) policy->ReleaseHandle(a_handle);
		}
	}

	std::uint64_t HandleOf(RE::TESForm* a_form) { return a_form ? HandleFor(static_cast<RE::VMTypeID>(a_form->GetFormType()), a_form) : 0; }
	std::uint64_t HandleOf(RE::BGSBaseAlias* a_alias) { return a_alias ? HandleFor(a_alias->GetVMTypeID(), a_alias) : 0; }
	std::uint64_t HandleOf(RE::ActiveEffect* a_effect) { return HandleFor(RE::ActiveEffect::VMTYPEID, a_effect); }

	void RegisterModEvent(std::uint64_t a_handle, const std::string& a_event, const std::string& a_callback)
	{
		if (a_handle && g_modEvents.Register(a_event, a_handle, a_callback)) PersistHandle(a_handle);
	}

	void UnregisterModEvent(std::uint64_t a_handle, const std::string& a_event)
	{
		if (a_handle && g_modEvents.Unregister(a_event, a_handle)) ReleaseHandle(a_handle);
	}

	void UnregisterAllModEvents(std::uint64_t a_handle)
	{
		if (!a_handle) return;
		for (auto n = g_modEvents.UnregisterAll(a_handle); n > 0; --n) ReleaseHandle(a_handle);
	}

	void RegisterModEvent(RE::TESForm* a_form, const std::string& a_event, const std::string& a_callback) { RegisterModEvent(HandleOf(a_form), a_event, a_callback); }
	void UnregisterModEvent(RE::TESForm* a_form, const std::string& a_event) { UnregisterModEvent(HandleOf(a_form), a_event); }

	namespace
	{
		// ModEvent.Send の引数(積んだ順)。VM が送るときに Variable へ詰める。送り先ごとに 1 つ作る(VM が使い終わると消す)。
		class CustomArgs : public RE::BSScript::IFunctionArguments
		{
		public:
			explicit CustomArgs(const std::vector<ModEventArg>& a_args) : _args(a_args) {}

			bool operator()(RE::BSScrapArray<RE::BSScript::Variable>& a_dst) const override
			{
				a_dst.resize(static_cast<std::uint32_t>(_args.size()));
				for (std::size_t i = 0; i < _args.size(); ++i) {
					auto& dst = a_dst[static_cast<std::uint32_t>(i)];
					std::visit([&](const auto& v) {
						using T = std::decay_t<decltype(v)>;
						if constexpr (std::is_same_v<T, bool>) dst.SetBool(v);
						else if constexpr (std::is_same_v<T, std::int32_t>) dst.SetSInt(v);
						else if constexpr (std::is_same_v<T, float>) dst.SetFloat(v);
						else if constexpr (std::is_same_v<T, std::string>) dst.SetString(v);
						else dst.Pack(static_cast<RE::TESForm*>(v));
					}, _args[i]);
				}
				return true;
			}

		private:
			std::vector<ModEventArg> _args;
		};
	}

	void SendCustomModEvent(const std::string& a_event, const std::vector<ModEventArg>& a_args)
	{
		auto* vm = VM();
		if (!vm) return;
		for (const auto& r : g_modEvents.Snapshot(a_event))
			vm->SendEvent(r.handle, RE::BSFixedString(r.callback.c_str()), new CustomArgs(a_args));
	}

	// SKSE passes (eventName, strArg, numArg, sender) to the callback each object registered.
	void SendModEvent(RE::TESForm* a_sender, const std::string& a_event, const std::string& a_str, float a_num)
	{
		for (const auto& r : g_modEvents.Snapshot(a_event))
			Send(r.handle, r.callback, std::string(a_event), std::string(a_str), static_cast<float>(a_num), static_cast<RE::TESForm*>(a_sender));
		skyshim::plugins::NotifyModEvent(a_event, a_str, a_num, a_sender);  // SKSE プラグインの受け口へ
	}

	namespace
	{
		// 登録表(名前やキー番号 → ハンドルの集合)への追加と削除。登録 1 つにつき、ハンドルの保持 1 回。
		template <class Map, class Key>
		void AddTo(Map& a_map, const Key& a_key, std::uint64_t a_handle)
		{
			if (!a_handle) return;
			bool added = false;
			{ std::lock_guard l(g_mutex); added = a_map[a_key].insert(a_handle).second; }
			if (added) PersistHandle(a_handle);
		}

		template <class Map, class Key>
		void RemoveFrom(Map& a_map, const Key& a_key, std::uint64_t a_handle)
		{
			if (!a_handle) return;
			bool removed = false;
			{ std::lock_guard l(g_mutex); if (auto it = a_map.find(a_key); it != a_map.end()) removed = it->second.erase(a_handle) != 0; }
			if (removed) ReleaseHandle(a_handle);
		}

		template <class Map>
		void RemoveAll(Map& a_map, std::uint64_t a_handle)
		{
			if (!a_handle) return;
			std::size_t removed = 0;
			{ std::lock_guard l(g_mutex); for (auto& [key, handles] : a_map) removed += handles.erase(a_handle); }
			for (; removed > 0; --removed) ReleaseHandle(a_handle);
		}
	}

	void RegisterMenu(std::uint64_t a_handle, const std::string& a_menu) { AddTo(g_menus, a_menu, a_handle); }
	void UnregisterMenu(std::uint64_t a_handle, const std::string& a_menu) { RemoveFrom(g_menus, a_menu, a_handle); }
	void UnregisterAllMenus(std::uint64_t a_handle) { RemoveAll(g_menus, a_handle); }
	void RegisterKey(std::uint64_t a_handle, std::int32_t a_key) { AddTo(g_keys, a_key, a_handle); }
	void UnregisterKey(std::uint64_t a_handle, std::int32_t a_key) { RemoveFrom(g_keys, a_key, a_handle); }
	void UnregisterAllKeys(std::uint64_t a_handle) { RemoveAll(g_keys, a_handle); }

	void RegisterMenu(RE::TESForm* a_form, const std::string& a_menu) { RegisterMenu(HandleOf(a_form), a_menu); }
	void UnregisterMenu(RE::TESForm* a_form, const std::string& a_menu) { UnregisterMenu(HandleOf(a_form), a_menu); }
	void RegisterKey(RE::TESForm* a_form, std::int32_t a_key) { RegisterKey(HandleOf(a_form), a_key); }
	void UnregisterKey(RE::TESForm* a_form, std::int32_t a_key) { UnregisterKey(HandleOf(a_form), a_key); }

	void RegisterCrosshairRef(std::uint64_t a_handle)
	{
		if (!a_handle) return;
		bool added = false;
		{ std::lock_guard l(g_mutex); added = g_crosshair.insert(a_handle).second; }
		if (added) PersistHandle(a_handle);
	}

	void UnregisterCrosshairRef(std::uint64_t a_handle)
	{
		if (!a_handle) return;
		bool removed = false;
		{ std::lock_guard l(g_mutex); removed = g_crosshair.erase(a_handle) != 0; }
		if (removed) ReleaseHandle(a_handle);
	}

	namespace
	{
		// 毎フレーム(メインスレッド): 照準の対象が変わったら、登録しているスクリプトに OnCrosshairRefChange を送る。
		// SKSE はゲームの照準の処理に割り込んで送る。ここでは、照準の情報(CrosshairPickData)の対象を、フレームごとに比べる。
		void PollCrosshair()
		{
#if !defined(SKYRIM_SUPPORT_AE)  // CrosshairPickData の配置は 1.5.97 でしか確かめていない
			auto* pick = RE::CrosshairPickData::GetSingleton();
			if (!pick) return;
			const auto current = pick->target;
			std::set<std::uint64_t> targets;
			{
				std::lock_guard l(g_mutex);
				if (current == g_lastCrosshair) return;
				g_lastCrosshair = current;
				targets = g_crosshair;
			}
			if (targets.empty()) return;
			auto ref = current.get();
			for (auto h : targets) Send(h, "OnCrosshairRefChange", static_cast<RE::TESObjectREFR*>(ref.get()));
#endif
		}
	}

	bool IsKeyPressed(std::int32_t a_key)
	{
		if (a_key < 0 || a_key >= kMaxKeycode) return false;
		if (a_key < kMouseOffset) {
			auto* devices = RE::BSInputDeviceManager::GetSingleton();
			auto* keyboard = devices ? devices->GetKeyboard() : nullptr;
			// BSWin32KeyboardDevice::IsPressed は使わない(その .cpp が、定義の無い仮想関数を引き込んでリンクできない)。同じく、状態の最上位ビットを見る。
			return keyboard && (keyboard->curState[a_key] & 0x80) != 0;
		}
		std::lock_guard l(g_mutex);
		return g_pressedButtons.contains(a_key);
	}

	std::vector<std::int32_t> PressedKeys()
	{
		std::vector<std::int32_t> keys;
		for (std::int32_t k = 0; k < kMouseOffset; ++k)
			if (IsKeyPressed(k)) keys.push_back(k);
		std::lock_guard l(g_mutex);
		keys.insert(keys.end(), g_pressedButtons.begin(), g_pressedButtons.end());
		return keys;
	}

	// ---- セーブへの保存と復元(SKSE64 の Core_RevertCallback / Core_SaveCallback / Core_LoadCallback と同じ役目) ----
	// SKSE と同じく、メニュー・キー・MOD イベントの登録は、セーブごとのもの。ロードとニューゲームの前に消し、セーブに書き、ロードで戻す。
	// 以前は、起動中のメモリにしか無く、(1) 初期化のときだけ登録するスクリプトは、ゲームを起動し直すと通知が来ず、
	// (2) 同じ起動の中で別のセーブに移ると、前のセーブの登録が残っていた(docs/PROBLEMS.md の問題 52)。
	// 書く記録の形式は Skyshim 専用(種類名 'SKMR'、'SKKR'、'SKME'、'SKCR')。SKSE64 が書いた .skse の 'MENR' などは、形式が違うが、読んで戻す
	// (SKSE で作ったセーブを Skyshim でロードしても、初期化のときだけ登録するスクリプトのキーなどが失われないように。問題 65)。
	namespace
	{
		constexpr std::uint32_t Tag(char a, char b, char c, char d) { return (std::uint32_t(a) << 24) | (std::uint32_t(b) << 16) | (std::uint32_t(c) << 8) | std::uint32_t(d); }
		constexpr std::uint32_t kRecMenus = Tag('S', 'K', 'M', 'R'), kRecKeys = Tag('S', 'K', 'K', 'R'), kRecModEvents = Tag('S', 'K', 'M', 'E');
		// 照準の対象の変化(RegisterForCrosshairRef)の登録。SexLab 対応で追加した(この記録の無い古い co-save は、登録なしとして読む)。
		constexpr std::uint32_t kRecCrosshair = Tag('S', 'K', 'C', 'R');
		constexpr std::uint32_t kRecVersion = 1;
		// SKSE64 が書いた co-save の登録を読むときの状態(CoreLoad の上の説明を参照)。ロードの前(CoreRevert)に戻す。
		std::uint32_t g_skseSection = 0;  // いま読んでいる、鍵ごとの登録の種類(REGS の持ち主)
		int           g_skseRestored = 0;  // 戻した登録の数(ログ用)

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
		bool GetValue(T& a_value) { return skyshim::plugins::serialization::ReadCoreData(&a_value, sizeof(a_value)) == sizeof(a_value); }
		bool GetString(std::string& a_text)
		{
			std::uint16_t len = 0;
			if (!GetValue(len)) return false;
			a_text.resize(len);
			return skyshim::plugins::serialization::ReadCoreData(a_text.data(), len) == len;
		}
		bool GetHandle(std::uint64_t& a_handle)
		{
			std::uint64_t saved = 0;
			if (!GetValue(saved)) return false;
			// ロード順が変わっていれば直す。元の esp が無くなっていれば false(その登録は捨てる)。
			if (!skyshim::plugins::serialization::ResolveSavedHandle(saved, &a_handle)) a_handle = 0;
			return true;
		}

		bool CoreHasData()
		{
			{
				std::lock_guard l(g_mutex);
				for (const auto& [name, handles] : g_menus) if (!handles.empty()) return true;
				for (const auto& [key, handles] : g_keys) if (!handles.empty()) return true;
				if (!g_crosshair.empty()) return true;
			}
			for (const auto& [name, regs] : g_modEvents.All()) if (!regs.empty()) return true;
			return false;
		}

		void CoreRevert()
		{
			// 消す前に、登録ごとの保持を解放する(SKSE の RegistrationSet の Clear と同じ)。
			std::vector<std::uint64_t> held;
			{
				std::lock_guard l(g_mutex);
				for (const auto& [name, handles] : g_menus) held.insert(held.end(), handles.begin(), handles.end());
				for (const auto& [key, handles] : g_keys) held.insert(held.end(), handles.begin(), handles.end());
				held.insert(held.end(), g_crosshair.begin(), g_crosshair.end());
				g_menus.clear();
				g_keys.clear();
				g_crosshair.clear();
			}
			for (const auto& [name, regs] : g_modEvents.All())
				for (const auto& r : regs) held.push_back(r.handle);
			g_modEvents.Clear();
			for (const auto h : held) ReleaseHandle(h);
			g_skseSection = 0;
			g_skseRestored = 0;
		}

		// 確認用(環境変数 SKYSHIM_COSAVE_SKSE_FORMAT): SKSE64 と同じ形式で登録を書く。SKSE で作ったセーブの読み込み(CoreLoad の SKSE の部分)を、
		// 自動の確認で通すためのもの。形式は CoreLoad の上の説明のとおり。
		void CoreSaveSkseFormat()
		{
			using skyshim::plugins::serialization::WriteCoreRecord;
			constexpr std::uint32_t kVer = 1;
			std::vector<std::uint8_t> buf;
			const auto regs = [&](std::uint32_t a_section, const auto& a_writeRegs) {
				WriteCoreRecord(a_section, kVer, nullptr, 0);
				a_writeRegs();
				WriteCoreRecord(Tag('R', 'E', 'G', 'E'), kVer, nullptr, 0);
			};
			const auto flush = [&] {
				WriteCoreRecord(Tag('R', 'E', 'G', 'S'), kVer, buf.data(), static_cast<std::uint32_t>(buf.size()));
				buf.clear();
			};
			std::map<std::string, std::set<std::uint64_t>> menus;
			std::map<std::int32_t, std::set<std::uint64_t>> keys;
			std::set<std::uint64_t>                         crosshair;
			{
				std::lock_guard l(g_mutex);
				for (const auto& [name, handles] : g_menus) menus[name].insert(handles.begin(), handles.end());
				for (const auto& [key, handles] : g_keys) keys[key].insert(handles.begin(), handles.end());
				crosshair = g_crosshair;
			}
			regs(Tag('M', 'E', 'N', 'R'), [&] {
				for (const auto& [name, handles] : menus) {
					if (handles.empty()) continue;
					PutString(buf, name);
					PutValue(buf, static_cast<std::uint32_t>(handles.size()));
					for (const auto h : handles) PutValue(buf, h);
					flush();
				}
			});
			regs(Tag('K', 'E', 'Y', 'R'), [&] {
				for (const auto& [key, handles] : keys) {
					if (handles.empty()) continue;
					PutValue(buf, static_cast<std::uint32_t>(key));
					PutValue(buf, static_cast<std::uint32_t>(handles.size()));
					for (const auto h : handles) PutValue(buf, h);
					flush();
				}
			});
			regs(Tag('M', 'C', 'B', 'R'), [&] {
				for (const auto& [name, list] : g_modEvents.All()) {
					if (list.empty()) continue;
					PutString(buf, name);
					PutValue(buf, static_cast<std::uint32_t>(list.size()));
					for (const auto& r : list) {
						PutValue(buf, r.handle);
						PutString(buf, r.callback);
					}
					flush();
				}
			});
			PutValue(buf, static_cast<std::uint32_t>(crosshair.size()));
			for (const auto h : crosshair) PutValue(buf, h);
			WriteCoreRecord(Tag('C', 'H', 'R', 'R'), kVer, buf.data(), static_cast<std::uint32_t>(buf.size()));
		}

		void CoreSave()
		{
			if (std::getenv("SKYSHIM_COSAVE_SKSE_FORMAT")) {
				CoreSaveSkseFormat();
				return;
			}
			std::vector<std::uint8_t> buf;
			{
				std::lock_guard l(g_mutex);
				PutValue(buf, static_cast<std::uint32_t>(g_menus.size()));
				for (const auto& [name, handles] : g_menus) {
					PutString(buf, name);
					PutValue(buf, static_cast<std::uint32_t>(handles.size()));
					for (const auto h : handles) PutValue(buf, h);
				}
			}
			skyshim::plugins::serialization::WriteCoreRecord(kRecMenus, kRecVersion, buf.data(), static_cast<std::uint32_t>(buf.size()));

			buf.clear();
			{
				std::lock_guard l(g_mutex);
				PutValue(buf, static_cast<std::uint32_t>(g_keys.size()));
				for (const auto& [key, handles] : g_keys) {
					PutValue(buf, key);
					PutValue(buf, static_cast<std::uint32_t>(handles.size()));
					for (const auto h : handles) PutValue(buf, h);
				}
			}
			skyshim::plugins::serialization::WriteCoreRecord(kRecKeys, kRecVersion, buf.data(), static_cast<std::uint32_t>(buf.size()));

			buf.clear();
			const auto all = g_modEvents.All();
			PutValue(buf, static_cast<std::uint32_t>(all.size()));
			for (const auto& [name, regs] : all) {
				PutString(buf, name);
				PutValue(buf, static_cast<std::uint32_t>(regs.size()));
				for (const auto& r : regs) {
					PutValue(buf, r.handle);
					PutString(buf, r.callback);
				}
			}
			skyshim::plugins::serialization::WriteCoreRecord(kRecModEvents, kRecVersion, buf.data(), static_cast<std::uint32_t>(buf.size()));

			buf.clear();
			{
				std::lock_guard l(g_mutex);
				PutValue(buf, static_cast<std::uint32_t>(g_crosshair.size()));
				for (const auto h : g_crosshair) PutValue(buf, h);
			}
			skyshim::plugins::serialization::WriteCoreRecord(kRecCrosshair, kRecVersion, buf.data(), static_cast<std::uint32_t>(buf.size()));
		}

		// ---- SKSE64 が書いた co-save の登録(SKSE で作ったセーブを Skyshim でロードしたとき。問題 65) ----
		// 形式(SKSE64 の RegistrationMapHolder / RegistrationSetHolder、版 1):
		//  - 鍵ごとの登録(MENR メニュー名、KEYR キー番号、CTLR 操作名、MCBR ModEvent 名、AACT 動作の種類): 中身の無い見出しの記録のあとに、
		//    鍵ごとの 'REGS'(鍵、登録の数(4 バイト)、登録 × 数)が続き、'REGE' で終わる。鍵は、名前なら 長さ(2 バイト)+ 文字、番号なら 4 バイト。
		//  - 登録 = ハンドル(8 バイト)。MCBR だけ、その後ろにコールバック名(長さ 2 バイト + 文字)。
		//  - 鍵の無い登録(CHRR 照準、CAMR カメラ、NINU 3D の更新): 記録の中に、登録の数(4 バイト)と ハンドル × 数。
		// Skyshim が持たない種類(CTLR、AACT、CAMR、NINU)は、読み飛ばす。
		constexpr std::uint32_t kSkseMenus = Tag('M', 'E', 'N', 'R'), kSkseKeys = Tag('K', 'E', 'Y', 'R'), kSkseControls = Tag('C', 'T', 'L', 'R');
		constexpr std::uint32_t kSkseModEvents = Tag('M', 'C', 'B', 'R'), kSkseActions = Tag('A', 'A', 'C', 'T'), kSkseCrosshair = Tag('C', 'H', 'R', 'R');
		constexpr std::uint32_t kSkseRegs = Tag('R', 'E', 'G', 'S'), kSkseRegsEnd = Tag('R', 'E', 'G', 'E');

		bool AddRestored(std::uint32_t a_section, const std::string& a_name, std::int32_t a_key, std::uint64_t a_handle, const std::string& a_callback)
		{
			if (a_section == kSkseModEvents) return g_modEvents.Register(a_name, a_handle, a_callback);
			std::lock_guard l(g_mutex);
			return a_section == kSkseMenus ? g_menus[a_name].insert(a_handle).second : g_keys[a_key].insert(a_handle).second;
		}

		void LoadSkseRegs()
		{
			const auto    section = g_skseSection;
			const bool    named = section == kSkseMenus || section == kSkseControls || section == kSkseModEvents;
			std::string   name;
			std::int32_t  key = 0;
			std::uint32_t count = 0;
			if ((named ? !GetString(name) : !GetValue(key)) || !GetValue(count)) return;
			const bool keep = section == kSkseMenus || section == kSkseKeys || section == kSkseModEvents;
			for (std::uint32_t i = 0; i < count; ++i) {
				std::uint64_t h = 0;
				std::string   callback;
				if (!GetHandle(h)) return;
				if (section == kSkseModEvents && !GetString(callback)) return;
				if (!keep || !h) continue;
				if (AddRestored(section, name, key, h, callback)) {
					PersistHandle(h);
					++g_skseRestored;
				}
			}
		}

		void CoreLoad(std::uint32_t a_type, std::uint32_t a_version, std::uint32_t a_length)
		{
			switch (a_type) {
			case kSkseMenus:
			case kSkseKeys:
			case kSkseControls:
			case kSkseModEvents:
			case kSkseActions:
				g_skseSection = a_type;
				return;
			case kSkseRegs:
				if (g_skseSection) LoadSkseRegs();
				return;
			case kSkseRegsEnd:
				g_skseSection = 0;
				return;
			case kSkseCrosshair:
				{
					std::uint32_t count = 0;
					if (a_length < sizeof(count) || !GetValue(count)) return;
					for (std::uint32_t i = 0; i < count; ++i) {
						std::uint64_t h = 0;
						if (!GetHandle(h)) return;
						if (h) {
							RegisterCrosshairRef(h);
							++g_skseRestored;
						}
					}
					return;
				}
			default:
				break;
			}
			if (a_version != kRecVersion) return;
			std::uint32_t count = 0;
			if (a_type == kRecMenus || a_type == kRecKeys) {
				if (!GetValue(count)) return;
				for (std::uint32_t i = 0; i < count; ++i) {
					std::string  name;
					std::int32_t key = 0;
					if (a_type == kRecMenus ? !GetString(name) : !GetValue(key)) return;
					std::uint32_t n = 0;
					if (!GetValue(n)) return;
					for (std::uint32_t j = 0; j < n; ++j) {
						std::uint64_t h = 0;
						if (!GetHandle(h)) return;
						if (!h) continue;
						bool added = false;
						{
							std::lock_guard l(g_mutex);
							added = a_type == kRecMenus ? g_menus[name].insert(h).second : g_keys[key].insert(h).second;
						}
						if (added) PersistHandle(h);  // 復元した登録も保持する(SKSE と同じ)
					}
				}
			} else if (a_type == kRecModEvents) {
				if (!GetValue(count)) return;
				for (std::uint32_t i = 0; i < count; ++i) {
					std::string name;
					std::uint32_t n = 0;
					if (!GetString(name) || !GetValue(n)) return;
					for (std::uint32_t j = 0; j < n; ++j) {
						std::uint64_t h = 0;
						std::string   callback;
						if (!GetHandle(h) || !GetString(callback)) return;
						if (h && g_modEvents.Register(name, h, callback)) PersistHandle(h);
					}
				}
			} else if (a_type == kRecCrosshair) {
				if (!GetValue(count)) return;
				for (std::uint32_t i = 0; i < count; ++i) {
					std::uint64_t h = 0;
					if (!GetHandle(h)) return;
					if (h) RegisterCrosshairRef(h);
				}
			}
		}

		// SKSE64 が書いた登録を戻したときだけ、その数をログに書く(PLUGIN_COSAVE_CORE skse_registrations=...)。
		const char* CoreLoadSummary()
		{
			static char buf[64];
			if (g_skseRestored <= 0) return nullptr;
			std::snprintf(buf, sizeof(buf), "skse_registrations=%d", g_skseRestored);
			return buf;
		}
	}

	std::string DescribeRegistrations()
	{
		std::string out;
		{
			std::lock_guard l(g_mutex);
			for (const auto& [name, handles] : g_menus) if (!handles.empty()) out += "menu:" + name + "=" + std::to_string(handles.size()) + " ";
			for (const auto& [key, handles] : g_keys) if (!handles.empty()) out += "key:" + std::to_string(key) + "=" + std::to_string(handles.size()) + " ";
			if (!g_crosshair.empty()) out += "crosshair=" + std::to_string(g_crosshair.size()) + " ";
		}
		for (const auto& [name, regs] : g_modEvents.All()) if (!regs.empty()) out += "modevent:" + name + "=" + std::to_string(regs.size()) + " ";
		return out.empty() ? "(none)" : out;
	}

	void InstallSerialization()
	{
		skyshim::plugins::serialization::CoreData core;
		core.hasData = &CoreHasData;
		core.revert = &CoreRevert;
		core.save = &CoreSave;
		core.load = &CoreLoad;
		core.loadSummary = &CoreLoadSummary;
		skyshim::plugins::serialization::SetCoreData(core);
	}

	void InstallSinks()
	{
		if (auto* ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_menuSink);
		// 入力は、リストの先頭に追加する。SkyUI の入力処理は、メニューへのキー入力のたびに skse.GetLastKeycode / GetLastControl を読む。
		// そのため、「最後に押したキー」の記録が、メニューの入力処理より先に更新されている必要がある。
		if (auto* input = RE::BSInputDeviceManager::GetSingleton()) static_cast<RE::BSTEventSource<RE::InputEvent*>*>(input)->PrependEventSink(&g_inputSink);
		mainthread::AddFrameCallback(&PollCrosshair);
	}
}

namespace skyshim::events
{
	void StartRemap(const RE::GFxValue& a_target)
	{
		std::lock_guard l(g_mutex);
		g_remapTarget = std::make_shared<RE::GFxValue>(a_target);
		g_remapStart = std::chrono::steady_clock::now();
	}

	void SetLog(void (*a_log)(const char*, ...)) { g_diagLog = a_log; }

	// 最後に押した(a_isDown が真)、または離したキーの番号。
	std::int32_t LastKeycode(bool a_isDown)
	{
		std::int32_t key;
		{
			std::lock_guard l(g_mutex);
			key = a_isDown ? g_lastKeyDown : g_lastKeyUp;
		}
		// 診断: SkyUI が読んだ値(お気に入りの A/D キーが動かないときの切り分け用)。最初の数回だけ。
		// 値が前回と変わったときだけ出す(同じ値の繰り返しで、ログが埋まらないように)。
		static std::atomic<int> s_count{ 0 };
		static std::atomic<std::int32_t> s_prevDown{ -1 }, s_prevUp{ -1 };
		auto& prev = a_isDown ? s_prevDown : s_prevUp;
		if (g_diagLog && prev.exchange(key) != key && s_count++ < 80) g_diagLog("DIAG_GETLASTKEYCODE isDown=%d -> %d", a_isDown ? 1 : 0, key);
		return key;
	}

	// 最後に押した、または離したキーの操作名(例: "Jump")。
	std::string LastControl(bool a_isDown)
	{
		std::lock_guard l(g_mutex);
		return a_isDown ? g_lastControlDown : g_lastControlUp;
	}

	// 操作名に割り当てられているキーの番号。割り当てが無ければ -1。
	// a_device: 0 = キーボード、1 = マウス、2 = ゲームパッド。a_context: 入力の場面(0 = ゲームプレイ)。
	std::int32_t MappedKey(const std::string& a_control, std::int32_t a_device, std::int32_t a_context)
	{
		auto* map = RE::ControlMap::GetSingleton();
		if (!map || a_device < 0 || a_device > 2 || a_context < 0 || a_context >= static_cast<std::int32_t>(RE::UserEvents::INPUT_CONTEXT_ID::kTotal)) return -1;
		const auto device = static_cast<RE::INPUT_DEVICE>(a_device);
		const auto id = map->GetMappedKey(a_control, device, static_cast<RE::UserEvents::INPUT_CONTEXT_ID>(a_context));
		return id == 0xFF ? -1 : KeycodeOf(device, id);
	}

	// キー番号に割り当てられている操作名(ゲームプレイ時)。割り当てが無ければ空。
	std::string MappedControl(std::int32_t a_keycode)
	{
		auto* map = RE::ControlMap::GetSingleton();
		RE::INPUT_DEVICE device{};
		std::uint32_t    id = 0;
		if (!map || !DeviceAndId(a_keycode, device, id)) return {};
		return std::string(map->GetUserEventName(id, device, RE::UserEvents::INPUT_CONTEXT_ID::kGameplay));
	}
}
