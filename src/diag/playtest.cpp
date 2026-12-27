#include "playtest.h"

#include "../engine.h"
#include "../mainthread.h"
#include "../menuframework/menuframework.h"
#include "../user_dir.h"

#include "RE/Skyrim.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <thread>

namespace skyshim::diag
{
	namespace
	{
		using namespace std::chrono_literals;
		using Clock = std::chrono::steady_clock;

		LogFn g_log = nullptr;

		double Seconds() { return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }

		// 今の操作の場面(メニューごとに違う)で、そのキーに割り当てられた操作の名前。上の場面から順に探す。
		RE::BSFixedString ControlName(RE::INPUT_DEVICE a_device, std::uint32_t a_id)
		{
			const auto* const map = RE::ControlMap::GetSingleton();
			if (!map) return "";
			const auto& stack = map->contextPriorityStack;
			for (auto i = stack.size(); i-- > 0;) {
				if (const auto name = map->GetUserEventName(a_id, a_device, stack[i]); !name.empty()) return name;
			}
			return "";
		}

		// ゲームが入力を配る直前に、列の先頭へこちらの入力を足す。
		class Injector final : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			void Hold(RE::INPUT_DEVICE a_device, std::uint32_t a_id) { _device = a_device; _id = a_id; _until = Seconds() + kLongest; _wanted = true; }
			void Release() { _wanted = false; }
			void Combo(std::uint32_t a_id) { _combo = a_id; }  // 次の Hold の間、このキーも押しておく
			void Mouse(double a_perSecond) { _until = Seconds() + kLongest; _mouseSpeed = a_perSecond; }
			void Stop() { _wanted = false; _mouseSpeed = 0.0; }
			[[nodiscard]] bool Idle() const { return !_wanted && !_down && _mouseSpeed == 0.0; }

			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				if (!a_event) return RE::BSEventNotifyControl::kContinue;
				auto**       head = const_cast<RE::InputEvent**>(a_event);
				const double now = Seconds();
				if (now > _until) Stop();  // 試験のスレッドが止まっても、押したままにしない
				const bool   wanted = _wanted;
				if (wanted || _down) {
					if (wanted && !_down) { _since = now; _control = ControlName(_device, _id); }
					auto& e = Make<RE::ButtonEvent>(_button, RE::VTABLE_ButtonEvent[0].address(), RE::INPUT_EVENT_TYPE::kButton);
					e.Init(_device, static_cast<std::int32_t>(_id), wanted ? 1.0f : 0.0f, wanted && !_down ? 0.0f : static_cast<float>(now - _since) + 0.001f, _control);
					e.next = *head;
					*head = &e;
					if (const std::uint32_t id = _combo) {
						auto& c = Make<RE::ButtonEvent>(_button2, RE::VTABLE_ButtonEvent[0].address(), RE::INPUT_EVENT_TYPE::kButton);
						c.Init(RE::INPUT_DEVICE::kKeyboard, static_cast<std::int32_t>(id), e.value, e.heldDownSecs, ControlName(RE::INPUT_DEVICE::kKeyboard, id));
						c.next = *head;
						*head = &c;
						if (!wanted) _combo = 0;
					}
					_down = wanted;
				}
				if (const double speed = _mouseSpeed; speed != 0.0) {
					// 本物のマウスと同じく、たった時間に比例した移動量を渡す。
					_owed += speed * (std::min)(now - _lastMouse, 0.1);
					const int dx = static_cast<int>(_owed);
					_owed -= dx;
					if (dx) {
						auto& e = Make<RE::MouseMoveEvent>(_mouse, RE::VTABLE_MouseMoveEvent[0].address(), RE::INPUT_EVENT_TYPE::kMouseMove);
						e.device = RE::INPUT_DEVICE::kMouse;
						e.idCode = 10;
						e.Init(dx, 0, ControlName(RE::INPUT_DEVICE::kMouse, 10));
						e.next = *head;
						*head = &e;
					}
				}
				_lastMouse = now;
				++calls;
				return RE::BSEventNotifyControl::kContinue;
			}

			std::atomic<int> calls{ 0 };

		private:
			template <class T>
			static T& Make(std::byte* a_memory, std::uintptr_t a_table, RE::INPUT_EVENT_TYPE a_type)
			{
				*reinterpret_cast<std::uintptr_t*>(a_memory) = a_table;
				auto& e = *reinterpret_cast<T*>(a_memory);
				e.eventType = a_type;
				return e;
			}

			alignas(16) std::byte _button[sizeof(RE::ButtonEvent)]{};
			alignas(16) std::byte _button2[sizeof(RE::ButtonEvent)]{};
			alignas(16) std::byte _mouse[sizeof(RE::MouseMoveEvent)]{};
			std::atomic<RE::INPUT_DEVICE> _device{};
			std::atomic<std::uint32_t>    _id{ 0 };
			RE::BSFixedString             _control;
			std::atomic<std::uint32_t>    _combo{ 0 };
			std::atomic<bool>             _wanted{ false };
			std::atomic<double>           _mouseSpeed{ 0.0 };
			static constexpr double       kLongest = 10.0;
			std::atomic<double>           _until{ 0.0 };
			std::atomic<bool>             _down{ false };
			double                        _since{ 0.0 }, _lastMouse{ 0.0 }, _owed{ 0.0 };
		};
		Injector g_input;
		std::atomic<bool> g_stopped{ false };  // 途中でやめた

		// メインスレッドで実行し、終わるまで待つ。
		bool Main(std::function<void()> a_task)
		{
			if (g_stopped) return false;
			enum : int { kWaiting, kRunning, kDone, kCancelled };
			auto state = std::make_shared<std::atomic<int>>(kWaiting);
			mainthread::Post([state, task = std::move(a_task)] {
				int waiting = kWaiting;
				if (!state->compare_exchange_strong(waiting, kRunning)) return;
				try { task(); } catch (...) { g_stopped = true; }
				*state = kDone;
			});
			for (int i = 0; i < 600 && *state != kDone; ++i) std::this_thread::sleep_for(50ms);
			// 間に合わなければ取り消す。a_task は呼ぶ側の変数を指しているので、後から実行させない。実行中なら、終わるまで待つ。
			int waiting = kWaiting;
			if (state->compare_exchange_strong(waiting, kCancelled)) {
				g_stopped = true;  // 残りの段階も行わない
				g_log("PLAYTEST the main loop does not run");
				return false;
			}
			while (*state != kDone) std::this_thread::sleep_for(50ms);
			return !g_stopped;
		}

		template <class F>
		bool WaitFor(double a_seconds, F&& a_condition)
		{
			for (const double end = Seconds() + a_seconds; Seconds() < end; std::this_thread::sleep_for(100ms)) {
				bool ok = false;
				if (!Main([&] { ok = a_condition(); })) return false;
				if (ok) return true;
			}
			return false;
		}

		bool Open(std::string_view a_menu) { auto* const ui = RE::UI::GetSingleton(); return ui && ui->IsMenuOpen(a_menu); }
		void Console(const char* a_command) { Main([a_command] { engine::RunConsole(a_command); }); }

		using Vector = RE::NiPoint3;
		struct Speed { double perSecond{ 0.0 }; bool ok{ false }; };

		// a_read の値が、a_seconds の間に 1 秒あたりいくつ動いたか。
		Speed Measure(double a_seconds, const std::function<bool(Vector&)>& a_read)
		{
			Vector from, to;
			double start = 0.0, end = 0.0;
			bool   ok = false;
			Main([&] { ok = a_read(from); start = Seconds(); });
			if (!ok) return {};
			std::this_thread::sleep_for(std::chrono::duration<double>(a_seconds));
			Main([&] { ok = a_read(to); end = Seconds(); });
			return { ok ? from.GetDistance(to) / (end - start) : 0.0, ok };
		}

		void Report(const char* a_name, const Speed& a_speed)
		{
			if (a_speed.ok) g_log("PLAYTEST %s speed=%.4f", a_name, a_speed.perSecond);
			else g_log("PLAYTEST %s=NOT RUN (cannot read the position)", a_name);
		}

		void State(const char* a_step)
		{
			Main([a_step] {
				const auto* const map = RE::ControlMap::GetSingleton();
				auto* const ui = RE::UI::GetSingleton();
				std::string       stack;
				for (const auto c : map->contextPriorityStack) stack += std::to_string(static_cast<int>(c)) + " ";
				std::string open;
				for (const auto& [name, entry] : ui->menuMap)
					if (ui->IsMenuOpen(name)) open += std::string(name.c_str()) + ", ";
				auto* const player = RE::PlayerCharacter::GetSingleton();
				const auto  at = player->GetPosition();
				g_log("PLAYTEST player at %.0f %.0f %.0f life=%d combat=%d weapon=%d speed=%.0f weight=%.0f/%.0f", at.x, at.y, at.z, static_cast<int>(player->GetLifeState()), player->IsInCombat() ? 1 : 0,
					player->IsWeaponDrawn() ? 1 : 0, player->GetActorValue(RE::ActorValue::kSpeedMult), player->GetActorValue(RE::ActorValue::kInventoryWeight), player->GetActorValue(RE::ActorValue::kCarryWeight));
				g_log("PLAYTEST step=%s contexts=%scontrols=0x%X ignore=%d paused=%d input calls=%d W=%s mouse=%s menus=%s", a_step, stack.c_str(), static_cast<unsigned>(map->enabledControls.underlying()),
					map->ignoreKeyboardMouse ? 1 : 0, ui->GameIsPaused() ? 1 : 0, g_input.calls.load(), ControlName(RE::INPUT_DEVICE::kKeyboard, 0x11).c_str(), ControlName(RE::INPUT_DEVICE::kMouse, 10).c_str(), open.c_str());
			});
		}

		// カメラの向き。
		bool Direction(Vector& a_out)
		{
			const auto* const camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->cameraRoot) return false;
			const auto& m = camera->cameraRoot->world.rotate;
			a_out = { m.entry[0][1], m.entry[1][1], m.entry[2][1] };
			return true;
		}

		void Walk()
		{
			State("walk");
			g_input.Hold(RE::INPUT_DEVICE::kKeyboard, 0x11);
			std::this_thread::sleep_for(1s);
			Report("walk", Measure(2.0, [](Vector& v) { v = RE::PlayerCharacter::GetSingleton()->GetPosition(); return true; }));
			g_input.Release();
			g_input.Mouse(300.0);
			std::this_thread::sleep_for(300ms);
			Report("mouse look", Measure(1.0, [](Vector& v) { v = { RE::PlayerCharacter::GetSingleton()->GetAngleZ(), 0, 0 }; return true; }));
			g_input.Mouse(0.0);
		}

		void FreeCamera()
		{
			Console("tfc");
			std::this_thread::sleep_for(1s);
			g_input.Hold(RE::INPUT_DEVICE::kKeyboard, 0x11);
			std::this_thread::sleep_for(500ms);
			Report("free camera", Measure(1.5, [](Vector& v) {
				auto* const camera = RE::PlayerCamera::GetSingleton();
				if (!camera || !camera->currentState || camera->currentState->id != RE::CameraState::kFree) return false;
				camera->currentState->GetTranslation(v);
				return true;
			}));
			g_input.Release();
			std::this_thread::sleep_for(200ms);
			Console("tfc");
			std::this_thread::sleep_for(500ms);
		}

		void Menu(std::string_view a_name, RE::UI_MESSAGE_TYPE a_type)
		{
			const RE::BSFixedString name(a_name.data());
			Main([&] { RE::UIMessageQueue::GetSingleton()->AddMessage(name, a_type, nullptr); });
		}

		void Map()
		{
			Menu(RE::MapMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
			if (!WaitFor(10.0, [] { return Open(RE::MapMenu::MENU_NAME); })) { g_log("PLAYTEST map=FAIL (did not open)"); return; }
			std::this_thread::sleep_for(4s);
			State("map");
			const auto position = [](Vector& v) {
				const auto menu = RE::UI::GetSingleton()->GetMenu<RE::MapMenu>(RE::MapMenu::MENU_NAME);
				const auto* const root = menu ? menu->camera.cameraRoot.get() : nullptr;
				if (root) v = root->world.translate;
				return root != nullptr;
			};
			struct { const char* name; std::uint32_t key; } keys[] = { { "map right", 0x20 }, { "map up", 0x11 }, { "map left", 0x1E }, { "map down", 0x1F } };
			for (const auto& k : keys) {
				g_input.Hold(RE::INPUT_DEVICE::kKeyboard, k.key);
				std::this_thread::sleep_for(150ms);
				Report(k.name, Measure(0.6, position));
				g_input.Release();
				std::this_thread::sleep_for(500ms);
			}
			Menu(RE::MapMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide);
			g_log(WaitFor(10.0, [] { return !Open(RE::MapMenu::MENU_NAME); }) ? "PLAYTEST map closed" : "PLAYTEST map=FAIL (did not close)");
			std::this_thread::sleep_for(1s);
		}

		void Lockpick()
		{
			RE::ObjectRefHandle chest;
			Main([&] {
				engine::RunConsole("player.additem a 20");
				auto* const player = RE::PlayerCharacter::GetSingleton();
				for (auto* const base : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESObjectCONT>()) {
					if (!base || !base->GetName() || std::strcmp(base->GetName(), "Chest") != 0) continue;
					const auto ref = player->PlaceObjectAtMe(base, false);
					auto* const lock = ref ? ref->AddLock() : nullptr;
					if (!lock) return;
					lock->baseLevel = 1;
					lock->SetLocked(true);
					chest = ref->GetHandle();
					return;
				}
			});
			std::this_thread::sleep_for(2s);
			Main([&] { if (const auto ref = chest.get()) RE::LockpickingMenu::OpenMenu(ref.get()); });
			if (!WaitFor(10.0, [] { return Open(RE::LockpickingMenu::MENU_NAME); })) { g_log("PLAYTEST lockpick=FAIL (did not open)"); return; }
			std::this_thread::sleep_for(3s);
			State("lockpick");
			const auto angle = [](float RE::LockpickingMenu::* a_member) {
				return [a_member](Vector& v) {
					const auto menu = RE::UI::GetSingleton()->GetMenu<RE::LockpickingMenu>(RE::LockpickingMenu::MENU_NAME);
					if (menu) v = { menu.get()->*a_member, 0, 0 };
					return menu != nullptr;
				};
			};
			Main([] { const auto menu = RE::UI::GetSingleton()->GetMenu<RE::LockpickingMenu>(RE::LockpickingMenu::MENU_NAME); if (menu) g_log("PLAYTEST lockpick opened pick=%.2f sweet=%.2f", menu->pickAngle, menu->sweetSpotAngle); });
			g_input.Mouse(-100.0);
			std::this_thread::sleep_for(1500ms);  // 端まで
			g_input.Mouse(100.0);
			std::this_thread::sleep_for(200ms);
			Report("lockpick pick", Measure(0.5, angle(&RE::LockpickingMenu::pickAngle)));
			g_input.Mouse(0.0);
			Menu(RE::LockpickingMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide);
			g_log(WaitFor(10.0, [] { return !Open(RE::LockpickingMenu::MENU_NAME); }) ? "PLAYTEST lockpick closed" : "PLAYTEST lockpick=FAIL (did not close)");
			Main([&] { if (const auto ref = chest.get()) ref->Disable(); });  // 後の歩行の邪魔になる
			std::this_thread::sleep_for(1s);
		}

		void Dialogue()
		{
			std::string name;
			for (int skip = 0; skip < 6; ++skip) {
				Main([&] {
					name.clear();
					auto* const player = RE::PlayerCharacter::GetSingleton();
					int         left = skip;
					for (const auto& handle : RE::ProcessLists::GetSingleton()->highActorHandles) {
						const auto actor = handle.get();
						if (!actor || actor.get() == player || actor->IsDead() || !actor->Is3DLoaded() || !actor->GetRace() || !actor->GetRace()->AllowsPCDialogue()) continue;
						if (left--) continue;
						actor->MoveTo(player);
						name = actor->GetName();
						actor->ActivateRef(player, 0, nullptr, 0, false);
						break;
					}
				});
				if (name.empty()) break;
				if (!WaitFor(5.0, [] { return Open(RE::DialogueMenu::MENU_NAME); })) continue;
				g_log("PLAYTEST dialogue opened with %s", name.c_str());
				std::this_thread::sleep_for(3s);
				State("dialogue");
				// 会話の間は、カーソルが画面の端にあると、視点が動く。
				Main([] { auto* const c = RE::MenuCursor::GetSingleton(); c->cursorPosX = c->screenWidthX - 1.0f; c->cursorPosY = c->screenWidthY * 0.5f; });
				std::this_thread::sleep_for(100ms);
				Report("dialogue look", Measure(0.3, [](Vector& v) { return Direction(v); }));
				Main([] { auto* const c = RE::MenuCursor::GetSingleton(); c->cursorPosX = c->screenWidthX * 0.5f; });
				Menu(RE::DialogueMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide);
				g_log(WaitFor(10.0, [] { return !Open(RE::DialogueMenu::MENU_NAME); }) ? "PLAYTEST dialogue closed" : "PLAYTEST dialogue=FAIL (did not close)");
				std::this_thread::sleep_for(1s);
				return;
			}
			g_log("PLAYTEST dialogue=NOT RUN (nobody answered)");
		}

		void Combat()
		{
			State("combat");
			Console("tgm");
			Console("player.placeatme 23abe 1");  // 狼
			const bool fight = WaitFor(20.0, [] { return RE::PlayerCharacter::GetSingleton()->IsInCombat(); });
			for (int i = 0; fight && i < 6; ++i) {
				g_input.Hold(RE::INPUT_DEVICE::kMouse, 0);
				std::this_thread::sleep_for(150ms);
				g_input.Release();
				std::this_thread::sleep_for(800ms);
			}
			g_log(fight ? "PLAYTEST combat ran" : "PLAYTEST combat=NOT RUN (no enemy came)");
			Console("tgm");
			Main([] {
				for (const auto& handle : RE::ProcessLists::GetSingleton()->highActorHandles)
					if (const auto a = handle.get(); a && a->GetActorBase() && a->GetActorBase()->GetFormID() == 0x23ABE) a->Disable();
			});
			WaitFor(15.0, [] { return !RE::PlayerCharacter::GetSingleton()->IsInCombat(); });
		}

		// ゲームが配ったキーを数える。メニュー(src/menuframework)が取ったものは、ここまで来ない。
		class KeyCounter final : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				for (const auto* e = a_event ? *a_event : nullptr; e; e = e->next)
					if (const auto* const b = e->AsButtonEvent(); b && b->GetDevice() == RE::INPUT_DEVICE::kKeyboard && b->GetIDCode() == kKey) ++count;
				return RE::BSEventNotifyControl::kContinue;
			}
			static constexpr std::uint32_t kKey = 0x44;  // F10。ゲームでは何も起きないキー(J などは、名前を付けずに渡しても、ゲームが番号で見て画面を開く)
			std::atomic<int> count{ 0 };
		};
		KeyCounter g_keys;

		// SDK で作ったプラグインの設定画面。例のプラグイン(menuframework_example.dll)を入れて使う。
		// 入力は、機器から読んだものと同じ列に足すので、メニューの割り込みより前から通る。
		void ModMenu()
		{
			const auto tap = [](std::uint32_t a_key) {
				for (const float value : { 1.0f, 0.0f }) {
					Main([&] { RE::BSInputEventQueue::GetSingleton()->AddButtonEvent(RE::INPUT_DEVICE::kKeyboard, static_cast<std::int32_t>(a_key), value, value > 0.0f ? 0.0f : 0.1f, RE::BSFixedString("")); });
					std::this_thread::sleep_for(100ms);
				}
			};
			// 開いているか、ゲームの時間が進むか、キーがゲームに届くか。
			const auto check = [&](const char* a_when, bool a_open) {
				bool  open = false, frozen = false;
				float from = 0.0f, to = 0.0f;
				const int before = g_keys.count;
				tap(KeyCounter::kKey);
				const int reached = g_keys.count - before;
				Main([&] { from = RE::Calendar::GetSingleton()->GetHour(); open = menuframework::IsActive(); frozen = RE::Main::GetSingleton()->freezeTime; });
				std::this_thread::sleep_for(2s);
				Main([&] { to = RE::Calendar::GetSingleton()->GetHour(); });
				const bool ok = open == a_open && frozen == a_open && (reached == 0) == a_open && (to == from) == a_open;
				g_log("PLAYTEST menu %s=%s (open=%d frozen=%d clock moved=%d keys reached the game=%d)", a_when, ok ? "PASS" : "FAIL", open, frozen, to != from, reached);
			};
			Main([] { static_cast<RE::BSTEventSource<RE::InputEvent*>*>(RE::BSInputDeviceManager::GetSingleton())->AddEventSink(&g_keys); });
			check("before", false);
			tap(0x3B);  // F1
			check("opened", true);
			for (const std::uint32_t key : { 0xD0, 0x1C, 0xD0, 0x1C }) { tap(key); std::this_thread::sleep_for(200ms); }  // ↓(節)、Enter で開く、↓(最初の項目)、Enter で選ぶ
			g_log("PLAYTEST menu shown");  // ここで、外から画面を撮ってよい
			std::this_thread::sleep_for(8s);
			tap(0x01);  // Esc
			check("closed", false);

			// 時間を止めるものが、ほかにもあるとき。止めた側が解除するまで止まったままで、解除した後に止まったままにならないか。
			const auto time = [&](const char* a_when, bool a_open, bool a_frozen, bool a_paused) {
				std::this_thread::sleep_for(500ms);
				bool open = false, frozen = false, paused = false;
				Main([&] { open = menuframework::IsActive(); frozen = RE::Main::GetSingleton()->freezeTime; paused = RE::UI::GetSingleton()->GameIsPaused(); });
				g_log("PLAYTEST menu %s=%s (open=%d frozen=%d paused=%d)", a_when, open == a_open && frozen == a_frozen && paused == a_paused ? "PASS" : "FAIL", open, frozen, paused);
			};
			constexpr std::uint32_t kF1 = 0x3B;
			tap(kF1);
			Console("tfc 1");
			time("free camera while open", true, true, false);
			tap(kF1);
			time("closed in free camera", false, true, false);
			tap(kF1);
			tap(kF1);
			time("opened and closed in free camera", false, true, false);
			tap(kF1);
			Console("tfc");
			time("free camera off while open", true, true, false);
			tap(kF1);
			time("closed after free camera", false, false, false);
			const auto journal = [](bool a_show) {
				Menu(RE::JournalMenu::MENU_NAME, a_show ? RE::UI_MESSAGE_TYPE::kShow : RE::UI_MESSAGE_TYPE::kHide);
				if (!WaitFor(5.0, [a_show] { return Open(RE::JournalMenu::MENU_NAME) == a_show; })) g_log("PLAYTEST menu journal=FAIL (did not %s)", a_show ? "open" : "close");
			};
			tap(kF1);
			journal(true);
			time("journal while open", true, true, true);
			tap(kF1);
			time("closed in the journal", false, false, true);
			tap(kF1);
			journal(false);
			time("journal closed while open", true, true, false);

			// 開いたままのロード。
			Main([] { RE::BGSSaveLoadManager::GetSingleton()->Save("SkyshimPlayTest"); });
			std::this_thread::sleep_for(6s);
			Main([] { RE::BGSSaveLoadManager::GetSingleton()->Load("SkyshimPlayTest", false); });
			std::this_thread::sleep_for(3s);
			const bool loaded = WaitFor(60.0, [] { const auto* p = RE::PlayerCharacter::GetSingleton(); return p && p->Is3DLoaded() && !Open(RE::LoadingMenu::MENU_NAME) && !Open(RE::FaderMenu::MENU_NAME); });
			if (!loaded) g_log("PLAYTEST menu load=FAIL (the save was not loaded)");
			check("open after loading", true);
			tap(kF1);
			check("closed after loading", false);
			Main([] { static_cast<RE::BSTEventSource<RE::InputEvent*>*>(RE::BSInputDeviceManager::GetSingleton())->RemoveEventSink(&g_keys); });
			tap(kF1);  // 開いたまま、ゲームを終わる
			time("left open", true, true, false);
		}

		void Steps()
		{
			std::this_thread::sleep_for(8s);
			Console("coc Riverwood");
			std::this_thread::sleep_for(3s);
			if (!WaitFor(90.0, [] { const auto* p = RE::PlayerCharacter::GetSingleton(); return p && p->Is3DLoaded() && !Open(RE::LoadingMenu::MENU_NAME) && !Open(RE::MainMenu::MENU_NAME); })) { g_log("PLAYTEST done INCOMPLETE (not loaded)"); return; }
			std::this_thread::sleep_for(6s);
			Main([] { if (auto* const s = RE::GetINISetting("bShowTutorials:Interface")) s->data.b = false; });  // 説明の画面が開くと、ゲームが止まる
			Main([] { auto* const m = RE::BSInputDeviceManager::GetSingleton(); static_cast<RE::BSTEventSource<RE::InputEvent*>*>(m)->PrependEventSink(&g_input); });
			std::this_thread::sleep_for(500ms);
			g_log("PLAYTEST start foreground=%d input calls=%d", engine::GameInForeground() ? 1 : 0, g_input.calls.load());
			// SKYSHIM_PLAYTEST=map,lockpick のように書くと、その段階だけを行う(1 なら全部)。
			const std::string only = std::getenv("SKYSHIM_PLAYTEST");
			const auto        step = [&](const char* a_name, void (*a_run)()) { if (only == "1" || only.find(a_name) != std::string::npos) a_run(); };
			step("walk", Walk);
			step("camera", FreeCamera);
			step("map", Map);
			step("dialogue", Dialogue);
			step("lockpick", Lockpick);
			step("combat", Combat);
			if (only.find("menu") != std::string::npos) ModMenu();  // 例のプラグインが要るので、1(全部)には入れない
			State("end");
			if (only == "1" || only.find("osd") != std::string::npos) {
				// 内蔵の OSD の切り替え(左の Shift + Insert)。2 回押して、元に戻す。
				for (int i = 0; i < 2; ++i) {
					g_input.Combo(0x2A);
					g_input.Hold(RE::INPUT_DEVICE::kKeyboard, 0xD2);
					std::this_thread::sleep_for(200ms);
					g_input.Release();
					std::this_thread::sleep_for(1500ms);
				}
			}
			if (g_stopped) return;
			g_log("PLAYTEST outside");  // ここで、外からウィンドウを操作してよい
			if (const char* const wait = std::getenv("SKYSHIM_PLAYTEST_WAIT")) std::this_thread::sleep_for(std::chrono::seconds(std::atoi(wait)));
			if (only != "1" && only.find("save") == std::string::npos) { g_log("PLAYTEST done"); Console("qqq"); return; }
			Console("coc Riverwood");  // 会話の相手から離れる
			std::this_thread::sleep_for(6s);
			Main([] { RE::BGSSaveLoadManager::GetSingleton()->Save("SkyshimPlayTest"); });
			std::this_thread::sleep_for(6s);
			Main([] { RE::BGSSaveLoadManager::GetSingleton()->Load("SkyshimPlayTest", false); });
			std::this_thread::sleep_for(3s);
			const bool loaded = WaitFor(60.0, [] { const auto* p = RE::PlayerCharacter::GetSingleton(); return p && p->Is3DLoaded() && !Open(RE::LoadingMenu::MENU_NAME) && !Open(RE::FaderMenu::MENU_NAME); });
			std::this_thread::sleep_for(3s);
			Walk();
			if (g_stopped) return;
			g_log(loaded ? "PLAYTEST done" : "PLAYTEST done INCOMPLETE (the save was not loaded)");
			std::this_thread::sleep_for(500ms);
			Console("qqq");
		}

		void Run()
		{
			try { Steps(); } catch (...) { g_stopped = true; }
			// 終わり方によらず、入力を離して、受け取りを外す。ゲームが続くなら、普通に操作できる。
			// 離した知らせを配り終えるまでは外さない(メインループが長く止まった後に再開しても、押したままにしない)。
			g_input.Stop();
			while (!g_input.Idle()) std::this_thread::sleep_for(50ms);
			mainthread::Post([] { if (auto* const m = RE::BSInputDeviceManager::GetSingleton()) static_cast<RE::BSTEventSource<RE::InputEvent*>*>(m)->RemoveEventSink(&g_input); });
			if (g_stopped) g_log("PLAYTEST done INCOMPLETE (stopped)");
		}
	}

	void StartPlayTestIfRequested(LogFn a_log)
	{
		if (!std::getenv("SKYSHIM_PLAYTEST")) return;
		if (TestUserDir(L"Documents").empty()) { a_log("PLAYTEST=off (SKYSHIM_USER_DIR is needed)"); return; }
		g_log = a_log;
		std::thread(Run).detach();
	}
}
