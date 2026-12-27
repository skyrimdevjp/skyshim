// Phase 3: REL / Address Library / engine singletons via CommonLib (MIT snapshot).
#include "engine.h"
#include "events/events.h"
#include "mainthread.h"
#include "vm_layout.h"
#include "scaleform/custom_menu.h"
#include "scaleform/extend_data.h"
#include "scaleform/inject.h"
#include "plugins/plugin_host.h"
#include "selftest_papyrus.h"
#include "crash/crash_log.h"
#include "bugfixes/bugfixes.h"
#include "diag/memory_dump.h"
#include "diag/playtest.h"
#include "renderperf/renderperf.h"
#if defined(SKYSHIM_ENGINE_FIXES)
#include "user_dir.h"
#include "enginefixes/enginefixes.h"
#endif
#if defined(SKYSHIM_PO3_TWEAKS)
#include "po3tweaks/po3tweaks.h"
#endif

#include "RE/Skyrim.h"
#include "REL/Relocation.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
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

	// コンソールの命令を 1 つ実行する(メインスレッドで呼ぶ)。
	void RunConsole(const char* a_command)
	{
		auto* factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::Script>();
		auto* script = factory ? factory->Create() : nullptr;
		if (!script) return;
		script->SetCommand(a_command);
		script->CompileAndRun(nullptr);
		delete script;
	}

	namespace
	{
		// 自動の確認(環境変数 SKYSHIM_SELFTEST を設定して起動したときだけ動く)。人が操作しなくても、セーブとロードの処理を通す。
		// メインメニューから、コンソールの命令でゲームを始め(coc)、「SkyshimSelfTest」という名前でセーブし、そのセーブをロードする。
		// プラグインへのメッセージと co-save(.skse)の確認に使う(docs\BUILD.md の 10.8)。できたセーブは、確認のあとで消す。
		// メインスレッドで a_fn を実行し、実行されるまで待つ(最大 a_seconds 秒)。実行されなければ false。
		// ゲームは、ウィンドウが背面にある間、メインループの更新を止める(メインスレッドに回した処理が動かない)。
		// 以前は、決まった秒数だけ待って次へ進んでいたので、背面のときは何もせずに「done」まで進んでいた(まれに確認が進まない、の正体)。
		bool RunOnMain(LogFn a_log, const char* a_step, int a_seconds, std::function<void()> a_fn)
		{
			using namespace std::chrono_literals;
			auto done = std::make_shared<std::atomic_bool>(false);
			a_log("SELFTEST step=%s foreground=%d", a_step, GameInForeground() ? 1 : 0);
			skyshim::mainthread::Post([done, fn = std::move(a_fn)] {
				fn();
				done->store(true);
			});
			for (int i = 0; i < a_seconds * 10; ++i) {
				if (done->load()) return true;
				std::this_thread::sleep_for(100ms);
			}
			a_log("SELFTEST step=%s NOT EXECUTED in %d s (the main loop is not running; foreground=%d - the game pauses while its window is in the background)", a_step, a_seconds, GameInForeground() ? 1 : 0);
			return false;
		}

		void SelfTest(LogFn a_log)
		{
			using namespace std::chrono_literals;
			std::this_thread::sleep_for(15s);
			// SKYSHIM_SELFTEST=crash のときは、メインメニューでわざとアクセス違反を起こし、crash-*.log が書かれるかを確かめる。
			if (const char* mode = std::getenv("SKYSHIM_SELFTEST"); mode && _stricmp(mode, "crash") == 0) {
				// メインスレッドで起こす。ゲームのウィンドウが非アクティブでメインループが止まっているときは、20 秒待ってから、このスレッドで起こす
				// (クラッシュの記録が書かれるかの確認は、どのスレッドでもできる)。
				if (!RunOnMain(a_log, "crash", 20, [] { skyshim::crash::SelfTestCrash(); })) {
					a_log("SELFTEST step=crash on the self-test thread (the main loop is not running)");
					skyshim::crash::SelfTestCrash();
				}
				return;
			}
			// SKYSHIM_SELFTEST=loadonly: ゲームを始めずに、前回の「SkyshimSelfTest」をロードし、イベントの登録が戻ったかを記録する
			// (ゲームを起動し直したあとの復元の確認。docs/PROBLEMS.md の問題 52)。
			if (const char* mode = std::getenv("SKYSHIM_SELFTEST"); mode && _stricmp(mode, "loadonly") == 0) {
				a_log("SELFTEST registrations before load: %s", skyshim::events::DescribeRegistrations().c_str());
				const bool loaded = RunOnMain(a_log, "load", 60, [] {
					if (auto* m = RE::BGSSaveLoadManager::GetSingleton()) m->Load("SkyshimSelfTest", false);
				});
				if (loaded) std::this_thread::sleep_for(40s);
				a_log("SELFTEST registrations after load: %s", skyshim::events::DescribeRegistrations().c_str());
				a_log(loaded ? "SELFTEST done" : "SELFTEST done INCOMPLETE (a step was not executed)");
				return;
			}
			// SKYSHIM_SELFTEST_EVENTS: セーブの前にプレイヤーをメニュー・キー・MOD イベントに登録し、セーブのあとで保存されない登録(キー 49)を足す。
			// ロードのあとで、保存した登録は戻り、足した登録は消えているはず。
			const bool events = std::getenv("SKYSHIM_SELFTEST_EVENTS") != nullptr;
			// 行き先のセルは、環境変数 SKYSHIM_SELFTEST_CELL で変えられる(既定は Riverwood。メモリの少ない PC では、小さいセル qasmoke など)。
			std::string cell = "Riverwood";
			if (const char* c = std::getenv("SKYSHIM_SELFTEST_CELL"); c && *c) cell = c;
			a_log("SELFTEST cell=%s", cell.c_str());
			bool ok = RunOnMain(a_log, "coc", 60, [cell] { RunConsole(("coc " + cell).c_str()); });
			if (ok) {
				std::this_thread::sleep_for(45s);
				// SKYSHIM_SELFTEST_PAPYRUS: SexLab 対応で加えた SKSE の関数を、Papyrus の VM を通して呼ぶ(selftest_papyrus.cpp)。
				if (std::getenv("SKYSHIM_SELFTEST_PAPYRUS")) skyshim::selftest::RunPapyrusChecks(a_log);
				// カメラを一人称にして、三人称に戻す(プラグインへの Camera のイベントの確認。問題 66)。
				RunOnMain(a_log, "camera-first", 30, [] { if (auto* c = RE::PlayerCamera::GetSingleton()) c->ForceFirstPerson(); });
				std::this_thread::sleep_for(2s);
				RunOnMain(a_log, "camera-third", 30, [] { if (auto* c = RE::PlayerCamera::GetSingleton()) c->ForceThirdPerson(); });
				std::this_thread::sleep_for(2s);
				ok = RunOnMain(a_log, "save", 60, [a_log, events] {
					// ゲームが始まっているか(メインメニューが閉じ、プレイヤーがセルにいるか)を記録してから、セーブする。
					auto*       ui = RE::UI::GetSingleton();
					auto*       player = RE::PlayerCharacter::GetSingleton();
					const auto* cell = player ? player->GetParentCell() : nullptr;
					a_log("SELFTEST state mainMenu=%d player=%d cell=%08X", (ui && ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) ? 1 : 0, player ? 1 : 0, cell ? cell->GetFormID() : 0);
					if (events && player) {
						skyshim::events::RegisterMenu(player, "TweenMenu");
						skyshim::events::RegisterKey(player, 48);
						skyshim::events::RegisterModEvent(player, "SkyshimTest", "OnSkyshimTest");
						skyshim::events::RegisterCrosshairRef(skyshim::events::HandleOf(player));
						a_log("SELFTEST registrations saved: %s", skyshim::events::DescribeRegistrations().c_str());
					}
					if (auto* m = RE::BGSSaveLoadManager::GetSingleton()) m->Save("SkyshimSelfTest");
				});
			}
			if (ok && events) {
				std::this_thread::sleep_for(5s);
				RunOnMain(a_log, "register-after-save", 30, [a_log] {
					if (auto* player = RE::PlayerCharacter::GetSingleton()) skyshim::events::RegisterKey(player, 49);
					a_log("SELFTEST registrations before load: %s", skyshim::events::DescribeRegistrations().c_str());
				});
			}
			if (ok) {
				std::this_thread::sleep_for(15s);
				ok = RunOnMain(a_log, "load", 60, [] {
					if (auto* m = RE::BGSSaveLoadManager::GetSingleton()) m->Load("SkyshimSelfTest", false);
				});
			}
			if (ok) std::this_thread::sleep_for(40s);
			if (events) a_log("SELFTEST registrations after load: %s", skyshim::events::DescribeRegistrations().c_str());
			// SKYSHIM_SELFTEST_DELETE: ロードのあとで、そのセーブを消し、.ess と .skse の両方が消えたかを記録する。
			// 試験用のフォルダ(SKYSHIM_USER_DIR)を使っているときだけ(利用者のセーブのフォルダでは行わない)。
			if (const auto docs = skyshim::TestUserDir(L"Documents"); ok && !docs.empty() && std::getenv("SKYSHIM_SELFTEST_DELETE")) {
				const auto base = docs / "My Games" / "Skyrim Special Edition" / "Saves";
				const auto state = [base, a_log](const char* a_when) {
					std::error_code ec;
					a_log("SELFTEST %s: ess=%d skse=%d", a_when, std::filesystem::exists(base / "SkyshimSelfTest.ess", ec) ? 1 : 0, std::filesystem::exists(base / "SkyshimSelfTest.skse", ec) ? 1 : 0);
				};
				state("before delete");
				ok = RunOnMain(a_log, "delete", 60, [] { skyshim::plugins::DeleteSaveForTest("SkyshimSelfTest"); });
				state("after delete");
			}
			// 途中で止まったときは INCOMPLETE を付ける(「done」だけを見て、通ったと読み違えないように)。
			a_log(ok ? "SELFTEST done" : "SELFTEST done INCOMPLETE (a step was not executed; rerun with the game window in the foreground)");
		}

		// ---- クラッシュの記録に渡す、ゲームの中身の説明 ----
		// a_object は、RTTI から見つけた TESForm か NiObjectNET の部分の先頭(それ以外のクラスなら、オブジェクトの先頭)。
		// 読めないメモリに触っても、呼び出し側(crash_log.cpp)が例外を捕まえる。
		bool Has(const char* a_list, const char* a_name)
		{
			return a_list && std::strstr(a_list, a_name) != nullptr;
		}

		bool DescribeObject(const void* a_object, const char* a_rtti, const char* a_bases, char* a_out, std::size_t a_size)
		{
			if (std::strcmp(a_rtti, "TESForm") == 0 || Has(a_bases, "TESForm")) {
				const auto* form = static_cast<const RE::TESForm*>(a_object);
				const auto* name = form->GetName();
				const auto* edid = form->GetFormEditorID();
				const auto* file = form->GetFile(0);
				const auto  fname = file ? file->GetFilename() : std::string_view{};
				snprintf(a_out, a_size, "FormID %08X %s \"%s\" %s%s%s", form->GetFormID(), RE::FormTypeToString(form->GetFormType()).data(),
					name ? name : "", edid && *edid ? edid : "", fname.empty() ? "" : " from ", fname.empty() ? "" : fname.data());
				// TESObjectREFR なら、置かれているベースのフォームも。
				if (Has(a_bases, "TESObjectREFR") || std::strcmp(a_rtti, "TESObjectREFR") == 0) {
					const auto* ref = static_cast<const RE::TESObjectREFR*>(form);
					if (const auto* base = ref->GetBaseObject()) {
						const std::size_t used = std::strlen(a_out);
						if (used < a_size) snprintf(a_out + used, a_size - used, " / base %08X %s \"%s\"", base->GetFormID(), RE::FormTypeToString(base->GetFormType()).data(), base->GetName() ? base->GetName() : "");
					}
				}
				return true;
			}
			if (std::strcmp(a_rtti, "NiObjectNET") == 0 || Has(a_bases, "NiObjectNET")) {
				const auto* node = static_cast<const RE::NiObjectNET*>(a_object);
				snprintf(a_out, a_size, "name \"%s\"", node->name.c_str() ? node->name.c_str() : "");
				return true;
			}
			return false;
		}

		void ListGamePlugins(skyshim::crash::EmitFn a_emit, void* a_ctx)
		{
			auto* dh = RE::TESDataHandler::GetSingleton();
			if (!dh) { a_emit("(TESDataHandler がまだ無い)", a_ctx); return; }
			char line[320];
			for (const auto* file : dh->files) {
				if (!file || file->GetCompileIndex() == 0xFF) continue;
				const auto name = file->GetFilename();
				if (file->GetCompileIndex() == 0xFE) snprintf(line, sizeof(line), "[FE:%03X] %.*s", file->GetSmallFileCompileIndex(), static_cast<int>(name.size()), name.data());
				else snprintf(line, sizeof(line), "[%02X]     %.*s", file->GetCompileIndex(), static_cast<int>(name.size()), name.data());
				a_emit(line, a_ctx);
			}
		}

		void ListSksePlugins(skyshim::crash::EmitFn a_emit, void* a_ctx)
		{
#if defined(SKYSHIM_ENGINE_FIXES)
			if (skyshim::enginefixes::Active()) a_emit("(Skyshim に内蔵) SSE Engine Fixes 7.0.20", a_ctx);
#endif
			if (skyshim::bugfixes::Active()) a_emit("(Skyshim に内蔵) Bug Fixes SSE", a_ctx);
#if defined(SKYSHIM_PO3_TWEAKS)
			if (skyshim::po3tweaks::Active()) a_emit("(Skyshim に内蔵) powerofthree's Tweaks 1.16.0", a_ctx);
#endif
			struct Ctx { skyshim::crash::EmitFn emit; void* ctx; } c{ a_emit, a_ctx };
			skyshim::plugins::ForEachLoaded([](const char* a_file, const char* a_name, std::uint32_t a_version, void* a_c) {
				auto* cc = static_cast<Ctx*>(a_c);
				char  line[320];
				snprintf(line, sizeof(line), "%s v%u (%s)", a_name, a_version, a_file);
				cc->emit(line, cc->ctx);
			}, &c);
		}
	}

	void InstallCrashDescribers()
	{
		skyshim::crash::Describers d;
		d.describeObject = &DescribeObject;
		d.listGamePlugins = &ListGamePlugins;
		d.listSksePlugins = &ListSksePlugins;
		skyshim::crash::SetDescribers(d);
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
					skyshim::scaleform::RegisterCustomMenu(a_log);  // 先に登録して、下の包みが _global.skse を入れるようにする
					skyshim::scaleform::InstallMenuWrappers(a_log);
					skyshim::scaleform::InstallExtendData(a_log);
					a_log("EVENT_SINKS_INSTALLED=PASS (menu open/close, input)");
					// SKSE プラグインへの kDataLoaded。SKSE はデータの読み込みの直後に送るが、その場所への割り込みは無いので、
					// メインメニューが開いた時点(データの読み込みは済んでいる)で、メインスレッドから送る。
					skyshim::plugins::NotifyDataLoaded();
					skyshim::diag::DumpMemoryIfRequested(a_log);  // 調査用(SKYSHIM_DUMP_MEMORY)
					skyshim::renderperf::OnDataLoaded();          // 計測用(SKYSHIM_RENDERPERF_BENCH)
					skyshim::diag::StartPlayTestIfRequested(a_log);       // 試験用(SKYSHIM_PLAYTEST)
					if (std::getenv("SKYSHIM_SELFTEST")) std::thread([a_log] { SelfTest(a_log); }).detach();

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
