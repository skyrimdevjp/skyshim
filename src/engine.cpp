// Phase 3: REL / Address Library / engine singletons via CommonLib (MIT snapshot).
#include "engine.h"
#include "events/events.h"
#include "mainthread.h"
#include "vm_layout.h"
#include "scaleform/extend_data.h"
#include "scaleform/inject.h"
#include "plugins/plugin_host.h"

#include "RE/Skyrim.h"
#include "REL/Relocation.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

namespace skyshim::engine
{
	namespace
	{
		template <class T>
		bool Ready(T* (*a_get)()) { return a_get() != nullptr; }
	}

	namespace { LogFn g_logFn = nullptr; }

	void LogCall(const char* a_name) { if (g_logFn) g_logFn("PAPYRUS_CALL %s", a_name); }

	namespace { bool g_diag = false; }
	void SetDiag(bool a_on) { g_diag = a_on; }
	bool Diag() { return g_diag; }

	bool Phase3Init(LogFn a_log)
	{
		g_logFn = a_log;
		const auto v = REL::Module::get().version();
		a_log("REL_MODULE=PASS base=%p version=%s", reinterpret_cast<void*>(REL::Module::get().base()), v.string().c_str());

		// Loading the database happens on first ID use; report_and_fail aborts on a missing file.
		REL::Relocation<std::uintptr_t> probe{ RELOCATION_ID(514178, 400327) };  // UI singleton pointer
		a_log("ADDRESS_LIBRARY=PASS");
		a_log("KNOWN_ID_RESOLVE=PASS id(UI singleton)=%llu addr=%p", 514178ull, reinterpret_cast<void*>(probe.address()));
		skyshim::mainthread::Install(a_log);  // per-frame main-thread task pump (needed by UI.* natives)
		return true;
	}

	void WaitForSingletons(LogFn a_log)
	{
		bool vm = false, ui = false, input = false, natives = false, tr = false, dumped = false, vmDumped = false, inputMsg = false;
		std::chrono::steady_clock::time_point trTime{};
		const auto start = std::chrono::steady_clock::now();
		while (std::chrono::steady_clock::now() - start < std::chrono::seconds(300)) {
			if (!ui && RE::UI::GetSingleton()) { ui = true; a_log("MENU_MANAGER=PASS (RE::UI)"); }
			if (!input && RE::BSInputDeviceManager::GetSingleton()) { input = true; a_log("INPUT_MANAGER=PASS"); }
			if (!vm && skyshim::VMImpl(RE::SkyrimVM::GetSingleton())) { vm = true; a_log("PAPYRUS_VM_POINTER=PASS"); }
			// SKSE プラグインへの kInputLoaded(SKSE は PlayerControls の構築の直後に送る)。
			if (!inputMsg && RE::BSInputDeviceManager::GetSingleton() && RE::PlayerControls::GetSingleton()) { inputMsg = true; skyshim::plugins::NotifyInputLoaded(); }

			// 診断(1.7.x 用): VM の本体は有るのに impl が空のとき、周辺の値を一度だけ出し、メンバーの位置を調べる。
			if (!vm && ui && input && !vmDumped && std::chrono::steady_clock::now() - start > std::chrono::seconds(20)) {
				vmDumped = true;
				const auto* p = reinterpret_cast<const std::uintptr_t*>(RE::SkyrimVM::GetSingleton());
				a_log("VM_DIAG singleton=%p", static_cast<const void*>(p));
				if (p) {
					for (int i = 0; i < 0x300 / 8; ++i)
						if (p[i] > 0x10000) a_log("VM_DIAG +0x%03X = %016llX", i * 8, static_cast<unsigned long long>(p[i]));
				}
			}

			// Natives are registered as soon as the VM exists (scripts must not run before this).
			if (!natives && ui && input && vm) {
				natives = true;
				const bool ok = skyshim::papyrus::RegisterAll(skyshim::VMImpl(RE::SkyrimVM::GetSingleton()));
				a_log("PAPYRUS_NATIVES_REGISTERED=%s", ok ? "PASS" : "FAIL");
				skyshim::plugins::OnPapyrusRegister(skyshim::VMImpl(RE::SkyrimVM::GetSingleton()));  // SKSE プラグインの Papyrus 関数
			}

			// Translations only once the main menu is open: the GFx loader/translator is then fully constructed
			// (importing right after the singletons appeared crashed the game).
			if (!tr && ui) {
				if (auto* u = RE::UI::GetSingleton(); u && u->IsMenuOpen(RE::MainMenu::MENU_NAME)) {
					tr = ImportModTranslations(a_log);
					skyshim::events::SetLog(Diag() ? a_log : nullptr);  // 入力とメニューの診断行は、診断が有効なときだけ
					skyshim::events::InstallSinks();  // menu-open/close and input sinks (Phase 6)
					skyshim::scaleform::InstallMenuWrappers(a_log);
					skyshim::scaleform::InstallExtendData(a_log);
					a_log("EVENT_SINKS_INSTALLED=PASS (menu open/close, input)");
					// SKSE プラグインへの kDataLoaded。SKSE はデータの読み込みの直後に送るが、その場所への割り込みは無いので、
					// メインメニューが開いた時点(データの読み込みは済んでいる)で、メインスレッドから送る。
					skyshim::plugins::NotifyDataLoaded();

					// 診断(1.7.104): 操作名からキー番号を引く処理(skse.GetMappedKey / Input.GetMappedKey)が、正しい値を返すか。
					// SkyUI のお気に入りメニューは、"Left"/"Right"(メニュー時)のキー番号で A/D を判定する。-1 なら、ControlMap の配置が違う。
					if (Diag()) {
						using CTX = RE::UserEvents::INPUT_CONTEXT_ID;
						a_log("DIAG_MAPPEDKEY Left/menu=%d Right/menu=%d Accept/menu=%d StrafeLeft/game=%d TogglePOV/game=%d Left/gamepad/menu=%d textEntry=%d",
							skyshim::events::MappedKey("Left", 0, static_cast<std::int32_t>(CTX::kMenuMode)), skyshim::events::MappedKey("Right", 0, static_cast<std::int32_t>(CTX::kMenuMode)),
							skyshim::events::MappedKey("Accept", 0, static_cast<std::int32_t>(CTX::kMenuMode)), skyshim::events::MappedKey("Strafe Left", 0, 0),
							skyshim::events::MappedKey("Toggle POV", 0, 0), skyshim::events::MappedKey("Left", 2, static_cast<std::int32_t>(CTX::kMenuMode)),
							RE::ControlMap::GetSingleton() ? static_cast<int>(RE::ControlMap::GetSingleton()->textEntryCount) : -99);
						// ControlMap の先頭 0x180 バイトのポインタ値(配置のずれを見つけるため。場面ごとの表へのポインタが並ぶ位置が、controlMap の先頭)。
						if (const auto* p = reinterpret_cast<const std::uintptr_t*>(RE::ControlMap::GetSingleton())) {
							for (int i = 0; i < 0x180 / 8; ++i)
								if (p[i] > 0x10000) a_log("CM_DIAG +0x%03X = %016llX", i * 8, static_cast<unsigned long long>(p[i]));
						}
					}
				}
			}

			// Debug aid (off): DumpTranslations(a_log) logs selected translation table entries; post it to the main thread when needed.
			(void)dumped;
			(void)trTime;
			if (natives && tr && inputMsg) return;
			std::this_thread::sleep_for(std::chrono::milliseconds(250));
		}
		a_log("PHASE3_TIMEOUT ui=%d input=%d vm=%d natives=%d translations=%d", ui, input, vm, natives, tr);
	}
}
