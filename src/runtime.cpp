// skyshim runtime entry. Phase 2: load before Papyrus / Scaleform; Phase 3 gates start here.
#include <windows.h>
#include <shlobj.h>
#include <psapi.h>
#include <share.h>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <cstring>
#include <string>
#include <vector>
#include <thread>

#include "engine.h"
#include "plugins/plugin_host.h"
#include "plugins/plugin_win.h"
#include "crash/crash_log.h"
#include "bugfixes/bugfixes.h"
#include "animqueuefix/animqueuefix.h"
#include "displaytweaks/displaytweaks.h"
#include "menuframework/menuframework.h"
#include "renderperf/renderperf.h"
#include "user_dir.h"
#if defined(SKYSHIM_ENGINE_FIXES)
#include "enginefixes/enginefixes.h"
#endif
#if defined(SKYSHIM_PO3_TWEAKS)
#include "po3tweaks/po3tweaks.h"
#endif
#if defined(SKYSHIM_PAPYRUS_VM)
#include "papyrusvm/papyrusvm.h"
#include "papyrusvm/patch_report.h"
#endif
#if defined(SKYSHIM_SCRAMBLED_BUGS)
#include "scrambledbugs/scrambledbugs.h"
#endif
#if defined(SKYSHIM_ACTOR_LIMIT_FIX)
#include "actorlimitfix/actorlimitfix.h"
#endif

#pragma comment(lib, "version.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "psapi.lib")

namespace
{
	FILE* g_log = nullptr;
	HMODULE g_self = nullptr;
	std::filesystem::path g_logDir;  // <Documents>\My Games\Skyrim Special Edition\Skyshim

	void LogNoexcept(const char* fmt, ...) noexcept
	{
		try {
			if (!g_log) return;
			va_list a;
			va_start(a, fmt);
			vfprintf(g_log, fmt, a);
			va_end(a);
			fputc('\n', g_log);
			fflush(g_log);
		} catch (...) {
		}
	}

	void Log(const char* fmt, ...)
	{
		if (!g_log) return;
		va_list a; va_start(a, fmt);
		vfprintf(g_log, fmt, a);
		va_end(a);
		fputc('\n', g_log);
		fflush(g_log);
	}

	void OpenLog()
	{
		wchar_t docs[MAX_PATH]{};
		auto    base = skyshim::TestUserDir(L"Documents");
		if (base.empty()) {
			if (FAILED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs))) return;
			base = docs;
		}
		auto dir = base / L"My Games" / L"Skyrim Special Edition" / L"Skyshim";
		std::error_code ec;
		std::filesystem::create_directories(dir, ec);
		g_logDir = dir;
		g_log = _wfsopen((dir / L"skyshim.log").c_str(), L"w", _SH_DENYWR);

		// 診断行(DIAG_* など)は、普段は出さない。このフォルダに diag.txt(中身は何でもよい)を置くか、
		// 環境変数 SKYSHIM_DIAG を設定して起動すると出る(問題の調査用。docs\PROBLEMS.md の 5 章)。
		const bool diagFile = std::filesystem::exists(dir / L"diag.txt", ec);
		const bool diagEnv = GetEnvironmentVariableW(L"SKYSHIM_DIAG", nullptr, 0) != 0;
		skyshim::engine::SetDiag(diagFile || diagEnv);
		Log("DIAG=%s (diag.txt=%d SKYSHIM_DIAG=%d)", (diagFile || diagEnv) ? "on" : "off", diagFile ? 1 : 0, diagEnv ? 1 : 0);
	}

	// Crash diagnostics: log the faulting address as module+offset (fatal exception codes only).
	LONG CALLBACK CrashLogger(EXCEPTION_POINTERS* a_ep)
	{
		const DWORD code = a_ep->ExceptionRecord->ExceptionCode;
		// 詳しい記録(crash-*.log)は src/crash が書く(致命的な種類だけ)。以下は、skyshim.log への短い記録。
		skyshim::crash::OnFirstChance(a_ep);
		if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_STACK_OVERFLOW &&
			code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_PRIV_INSTRUCTION) return EXCEPTION_CONTINUE_SEARCH;
		auto addr = reinterpret_cast<const void*>(a_ep->ExceptionRecord->ExceptionAddress);
		HMODULE mod = nullptr;
		char name[MAX_PATH]{};
		if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(addr), &mod))
			GetModuleFileNameA(mod, name, MAX_PATH);
		Log("EXCEPTION code=%08lX addr=%p module=%s +0x%llX thread=%lu", code, addr, name,
			static_cast<unsigned long long>(reinterpret_cast<const char*>(addr) - reinterpret_cast<const char*>(mod)), GetCurrentThreadId());

		// 呼び出しの経路を調べるため、スタックの上のほうから、ゲーム本体と Skyshim の中を指す値(戻り先)を、ログに出す。
		const auto  game = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
		const auto  self = reinterpret_cast<std::uintptr_t>(g_self);
		MODULEINFO  gi{}, si{};
		GetModuleInformation(GetCurrentProcess(), reinterpret_cast<HMODULE>(game), &gi, sizeof(gi));
		GetModuleInformation(GetCurrentProcess(), g_self, &si, sizeof(si));
		const auto* stack = reinterpret_cast<const std::uintptr_t*>(a_ep->ContextRecord->Rsp);
		int logged = 0;
		for (int i = 0; i < 256 && logged < 24; ++i) {
			// スタックの上端を越えたら止める(__try で読むと、その読み取り自体が「最初の例外」として VEH に届き、クラッシュの記録と混ざる)。
			if (!skyshim::plugins::win::IsReadable(&stack[i], sizeof(std::uintptr_t))) break;
			const std::uintptr_t v = stack[i];
			if (v >= game && v < game + gi.SizeOfImage) { Log("  STACK[%d] SkyrimSE.exe+0x%llX", i, static_cast<unsigned long long>(v - game)); ++logged; }
			else if (v >= self && v < self + si.SizeOfImage) { Log("  STACK[%d] skyshim.dll+0x%llX", i, static_cast<unsigned long long>(v - self)); ++logged; }
		}
		return EXCEPTION_CONTINUE_SEARCH;
	}

	struct Ver { unsigned a{}, b{}, c{}, d{}; };

	Ver ExeVersion(std::wstring& a_exePath)
	{
		wchar_t p[MAX_PATH]{};
		GetModuleFileNameW(nullptr, p, MAX_PATH);
		a_exePath = p;
		Ver v;
		DWORD h = 0, sz = GetFileVersionInfoSizeW(p, &h);
		if (!sz) return v;
		std::string buf(sz, '\0');
		if (!GetFileVersionInfoW(p, 0, sz, buf.data())) return v;
		// The fixed-info block reports 1.0.0.0 for SkyrimSE.exe; the string table holds the real version.
		struct { WORD lang, cp; }* tr = nullptr; UINT len = 0;
		if (VerQueryValueW(buf.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&tr), &len) && tr && len >= 4) {
			wchar_t q[64];
			swprintf_s(q, L"\\StringFileInfo\\%04x%04x\\FileVersion", tr->lang, tr->cp);
			wchar_t* s = nullptr;
			if (VerQueryValueW(buf.data(), q, reinterpret_cast<void**>(&s), &len) && s) {
				swscanf_s(s, L"%u.%u.%u.%u", &v.a, &v.b, &v.c, &v.d);
			}
		}
		return v;
	}

	// Address Library naming: 1.5.x -> version-*.bin, 1.6+ -> versionlib-*.bin
	bool CheckAddressLibrary(const Ver& v, const std::filesystem::path& gameDir)
	{
		char name[64];
		sprintf_s(name, (v.b <= 5 ? "version-%u-%u-%u-%u.bin" : "versionlib-%u-%u-%u-%u.bin"), v.a, v.b, v.c, v.d);
		auto p = gameDir / "Data" / "SKSE" / "Plugins" / name;
		bool ok = std::filesystem::exists(p);
		// Address Library often lives in a mod manager folder: SKYSHIM_ADDRLIB_DIR overrides.
		wchar_t ov[MAX_PATH]{};
		if (!ok && GetEnvironmentVariableW(L"SKYSHIM_ADDRLIB_DIR", ov, MAX_PATH)) {
			p = std::filesystem::path(ov) / name;
			ok = std::filesystem::exists(p);
		}
		Log("ADDRESS_DB_FILE=%s %s", ok ? "PASS" : "FAIL", p.string().c_str());
		return ok;
	}

	// SKSE プラグイン(Data\SKSE\Plugins の DLL)を読み込む。SKSE と同じく、WinMain の前に、メインスレッドで行う。
	// ログのフォルダに noplugins.txt を置くか、環境変数 SKYSHIM_NO_PLUGINS を設定すると、読み込まない(切り分け用)。
	// 環境変数 SKYSHIM_PLUGIN_DIR で、追加で探すフォルダを指定できる(MO2 を使わない確認用)。
	bool PluginsDisabled()
	{
		std::error_code ec;
		const bool offFile = !g_logDir.empty() && std::filesystem::exists(g_logDir / L"noplugins.txt", ec);
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_PLUGINS", nullptr, 0) != 0;
		static bool logged = false;
		if ((offFile || offEnv) && !logged) {
			logged = true;
			Log("PLUGINS=off (noplugins.txt=%d SKYSHIM_NO_PLUGINS=%d)", offFile ? 1 : 0, offEnv ? 1 : 0);
		}
		return offFile || offEnv;
	}

	// プラグインは、ログを <Documents>\My Games\Skyrim Special Edition\SKSE に書く。SKSE が作るフォルダなので、代わりに作っておく。
	void EnsureSkseLogDir()
	{
		std::error_code ec;
		if (!g_logDir.empty()) std::filesystem::create_directories(g_logDir.parent_path() / L"SKSE", ec);
	}

	// SKSE プラグインのプリロード。「<名前>_preload.txt」の目印がある <名前>.dll を、ゲームの静的な初期化より前に読み込み、
	// 公開関数 Initialize を呼ぶ。SSE Engine Fixes の Part 2(ゲームのフォルダに置く d3dx9_42.dll)と同じ役目。
	// メモリの割り当て処理を差し替える修正は、ゲームが最初の割り当てをする前に入れる必要があるため、この時点で呼ぶ。
	// ゲームのフォルダに d3dx9_42.dll があるときは、そちらがプリロードするので、何もしない(Initialize を 2 回呼ばない)。
	// 取り込んだ SSE Engine Fixes(src/enginefixes。1.5.97 用)が有効か。有効なら、外部の EngineFixes.dll は読み込まない(同じ場所を 2 回書き換えない)。
	bool g_engineFixes = false;
	constexpr const wchar_t* kEngineFixesDll = L"EngineFixes.dll";

#if defined(SKYSHIM_ENGINE_FIXES)
	void EngineFixesMessage(skyshim::plugins::Message a_type)
	{
		if (a_type == skyshim::plugins::kDataLoaded) skyshim::enginefixes::OnDataLoaded();
		else if (a_type == skyshim::plugins::kPostLoadGame) skyshim::enginefixes::OnPostLoadGame();
	}

	bool FileInPluginDirs(const std::filesystem::path& a_gameDir, const wchar_t* a_name)
	{
		std::error_code ec;
		if (std::filesystem::exists(a_gameDir / L"Data" / L"SKSE" / L"Plugins" / a_name, ec)) return true;
		wchar_t extra[MAX_PATH]{};
		return GetEnvironmentVariableW(L"SKYSHIM_PLUGIN_DIR", extra, MAX_PATH) && std::filesystem::exists(std::filesystem::path(extra) / a_name, ec);
	}
#endif

	// 取り込んだ SSE Engine Fixes を入れる。Engine Fixes のプリロードと同じく、ゲームの静的な初期化より前に行う
	// (メモリの割り当て処理の差し替えは、ゲームが最初の割り当てをする前でなければならない)。
	// 止める方法: ログのフォルダに noenginefixes.txt を置くか、環境変数 SKYSHIM_NO_ENGINE_FIXES を設定する(そのときは、外部の EngineFixes.dll が今までどおり読み込まれる)。
	void PreloadEngineFixes()
	{
#if defined(SKYSHIM_ENGINE_FIXES)
		std::error_code ec;
		const bool offFile = !g_logDir.empty() && std::filesystem::exists(g_logDir / L"noenginefixes.txt", ec);
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_ENGINE_FIXES", nullptr, 0) != 0;
		if (offFile || offEnv) { Log("ENGINE_FIXES=off (noenginefixes.txt=%d SKYSHIM_NO_ENGINE_FIXES=%d)", offFile ? 1 : 0, offEnv ? 1 : 0); return; }

		std::wstring exe;
		const Ver v = ExeVersion(exe);
		// SE 用のビルドは 1.5.97、AE 用のビルドは 1.7.104 だけ(書き換え先を、その版の実行ファイルで確かめてある)。
#if defined(SKYRIM_SUPPORT_AE)
		const bool           supported = (v.a == 1 && v.b == 7 && v.c == 104);
		const char* const    supportedText = "1.7.104";
		const wchar_t* const library = L"versionlib-1-7-104-0.bin";
#else
		const bool           supported = (v.a == 1 && v.b == 5 && v.c == 97);
		const char* const    supportedText = "1.5.97";
		const wchar_t* const library = L"version-1-5-97-0.bin";
#endif
		if (!supported) { Log("ENGINE_FIXES=off (built-in Engine Fixes supports %s only; runtime %u.%u.%u.%u)", supportedText, v.a, v.b, v.c, v.d); return; }
		const auto gameDir = std::filesystem::path(exe).parent_path();
		if (!std::filesystem::exists(gameDir / L"Data" / L"SKSE" / L"Plugins" / library, ec)) { Log("ENGINE_FIXES=off (Address Library for %s not found in Data/SKSE/Plugins)", supportedText); return; }
		// ゲームのフォルダのプリローダー(d3dx9_42.dll)が外部の EngineFixes.dll を読み込む構成では、そちらに任せる。
		if (skyshim::plugins::win::HasPreloaderDll() && FileInPluginDirs(gameDir, kEngineFixesDll)) {
			Log("ENGINE_FIXES=off (d3dx9_42.dll in the game folder preloads the external EngineFixes.dll)");
			return;
		}

		// Address Library と設定ファイル(Data\SKSE\Plugins\EngineFixes.toml)を、ゲームのフォルダからの相対パスで読む。
		SetCurrentDirectoryW(gameDir.c_str());
		try {
			g_engineFixes = skyshim::enginefixes::Preload(&Log, g_logDir.c_str());
		} catch (...) {
			Log("ENGINE_FIXES=FAIL (exception while installing)");
		}
		if (g_engineFixes) {
			skyshim::plugins::AddInternalListener(&EngineFixesMessage);
			skyshim::plugins::SetSkipped(kEngineFixesDll, "built-in Engine Fixes is active");
		}
#else
		Log("ENGINE_FIXES=off (not built for this runtime)");
#endif
	}

	void PreloadPlugins()
	{
		if (PluginsDisabled()) return;
		wchar_t exe[MAX_PATH]{};
		GetModuleFileNameW(nullptr, exe, MAX_PATH);
		const auto gameDir = std::filesystem::path(exe).parent_path();

		namespace win = skyshim::plugins::win;
		std::vector<std::wstring> dlls = win::ListPreloadDlls((gameDir / L"Data" / L"SKSE" / L"Plugins").wstring());
		wchar_t extra[MAX_PATH]{};
		if (GetEnvironmentVariableW(L"SKYSHIM_PLUGIN_DIR", extra, MAX_PATH)) {
			const auto more = win::ListPreloadDlls(extra);
			dlls.insert(dlls.end(), more.begin(), more.end());
		}
		// 取り込んだ Engine Fixes が有効なら、外部の EngineFixes.dll はプリロードしない。
		if (g_engineFixes) {
			std::erase_if(dlls, [](const std::wstring& a_dll) {
				if (_wcsicmp(a_dll.substr(a_dll.find_last_of(L'\\') + 1).c_str(), kEngineFixesDll) != 0) return false;
				Log("PLUGIN_PRELOAD file=EngineFixes.dll status=skipped (built-in Engine Fixes is active)");
				return true;
			});
		}
		if (dlls.empty()) return;
		if (win::HasPreloaderDll()) {
			Log("PLUGIN_PRELOAD=skipped (d3dx9_42.dll in the game folder preloads the plugins; %zu marked)", dlls.size());
			return;
		}

		EnsureSkseLogDir();
		// プラグインは、Address Library や設定ファイルを、ゲームのフォルダからの相対パスで読む。
		SetCurrentDirectoryW(gameDir.c_str());
		for (const auto& dll : dlls) {
			const std::string file = win::Utf8(dll.substr(dll.find_last_of(L'\\') + 1));
			unsigned long     error = 0;
			void* const       module = win::Load(dll, error);
			if (!module) {
				Log("PLUGIN_PRELOAD file=%s status=FAILED (LoadLibrary error %lu)", file.c_str(), error);
				continue;
			}
			void* const init = win::Export(module, "Initialize");
			if (!init) {
				Log("PLUGIN_PRELOAD file=%s status=loaded (no Initialize export)", file.c_str());
				continue;
			}
			const int r = win::CallVoid(init);
			Log("PLUGIN_PRELOAD file=%s status=%s", file.c_str(), r > 0 ? "Initialize called" : "exception in Initialize");
		}
	}

	// 取り込んだ Bug Fixes SSE 6(src/bugfixes。1.5.97 用。作者の許可を得て取り込んだもの)を入れる。SKSE がプラグインを読み込むのと同じ時点で、
	// ほかのプラグインより先に行う。有効なら、外部の BugFixesSSE.dll は読み込まない(同じ場所を 2 回書き換えない)。
	// 止める方法: ログのフォルダに nobugfixes.txt を置くか、環境変数 SKYSHIM_NO_BUG_FIXES を設定する(そのときは、外部の BugFixesSSE.dll が今までどおり読み込まれる)。
	void InstallBugFixes()
	{
		std::error_code ec;
		const bool offFile = !g_logDir.empty() && std::filesystem::exists(g_logDir / L"nobugfixes.txt", ec);
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_BUG_FIXES", nullptr, 0) != 0;
		if (offFile || offEnv) { Log("BUG_FIXES=off (nobugfixes.txt=%d SKYSHIM_NO_BUG_FIXES=%d)", offFile ? 1 : 0, offEnv ? 1 : 0); return; }
		if (skyshim::bugfixes::Install(&Log)) skyshim::plugins::SetSkipped(L"BugFixesSSE.dll", "built-in Bug Fixes SSE is active");
	}

	// Animation Queue Fix と同じ働き(src/animqueuefix。自作)。1.5.97 と 1.7.104 の両方。有効なら、外部の AnimationQueueFix.dll は読み込まない。
	// 止める方法: ログのフォルダに noanimqueuefix.txt を置くか、環境変数 SKYSHIM_NO_ANIM_QUEUE_FIX を設定する(そのときは、外部の DLL が今までどおり読み込まれる)。
	void InstallAnimQueueFix()
	{
		std::error_code ec;
		const bool offFile = !g_logDir.empty() && std::filesystem::exists(g_logDir / L"noanimqueuefix.txt", ec);
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_ANIM_QUEUE_FIX", nullptr, 0) != 0;
		if (offFile || offEnv) { Log("ANIM_QUEUE_FIX=off (noanimqueuefix.txt=%d SKYSHIM_NO_ANIM_QUEUE_FIX=%d)", offFile ? 1 : 0, offEnv ? 1 : 0); return; }
		if (skyshim::animqueuefix::Install(&Log)) skyshim::plugins::SetSkipped(L"AnimationQueueFix.dll", "built-in Animation Queue Fix is active");
	}

	// 取り込んだ powerofthree's Tweaks 1.16.0(src/po3tweaks。1.5.97 用。MIT)を入れる。SKSE がプラグインを読み込むのと同じ時点で、ほかのプラグインより先に行う
	// (修正そのものは、元と同じく PostLoad などのメッセージで入る)。有効なら、外部の po3_Tweaks.dll は読み込まない(同じ場所を 2 回書き換えない)。
	// ほかの MOD が GetModuleHandle(L"po3_Tweaks") と GetProcAddress("GetFormEditorID") で EditorID を引くので、skyshim.dll と同じフォルダの
	// 中継用の po3_Tweaks.dll(skyshim.dll の GetFormEditorID へ転送するだけの DLL。src/po3tweaks/forwarder)を読み込んでおく。
	// 止める方法: ログのフォルダに nopo3tweaks.txt を置くか、環境変数 SKYSHIM_NO_PO3_TWEAKS を設定する(そのときは、外部の po3_Tweaks.dll が今までどおり読み込まれる)。
	void InstallPo3Tweaks()
	{
#if defined(SKYSHIM_PO3_TWEAKS)
		std::error_code ec;
		const bool offFile = !g_logDir.empty() && std::filesystem::exists(g_logDir / L"nopo3tweaks.txt", ec);
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_PO3_TWEAKS", nullptr, 0) != 0;
		if (offFile || offEnv) { Log("PO3_TWEAKS=off (nopo3tweaks.txt=%d SKYSHIM_NO_PO3_TWEAKS=%d)", offFile ? 1 : 0, offEnv ? 1 : 0); return; }
		bool ok = false;
		try {
			ok = skyshim::po3tweaks::Install(&Log, g_logDir.c_str());
		} catch (...) {
			Log("PO3_TWEAKS=FAIL (exception while installing)");
		}
		if (!ok) return;
		skyshim::plugins::SetSkipped(L"po3_Tweaks.dll", "built-in powerofthree's Tweaks is active");

		wchar_t self[MAX_PATH]{};
		GetModuleFileNameW(g_self, self, MAX_PATH);
		const auto forwarder = std::filesystem::path(self).parent_path() / L"po3_Tweaks.dll";
		if (LoadLibraryW(forwarder.c_str())) Log("PO3_TWEAKS forwarder loaded (%s)", forwarder.string().c_str());
		else Log("PO3_TWEAKS forwarder not loaded (error %lu, %s); other mods cannot find GetFormEditorID", GetLastError(), forwarder.string().c_str());
#endif
	}

	// Papyrus VM 向けの自作調整(src/papyrusvm。PapyrusTweaks とは無関係)。有効なら PapyrusTweaks.dll は読み込まない。
	// 止める: nopapyrusvm.txt / nopyrustweaks.txt または SKYSHIM_NO_PAPYRUS_VM / SKYSHIM_NO_PAPYRUS_TWEAKS。
	bool InstallPapyrusVm()
	{
#if defined(SKYSHIM_PAPYRUS_VM)
		std::error_code ec;
		const bool offFile = !g_logDir.empty() &&
		                     (std::filesystem::exists(g_logDir / L"nopapyrusvm.txt", ec) ||
							 std::filesystem::exists(g_logDir / L"nopyrustweaks.txt", ec));
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_PAPYRUS_VM", nullptr, 0) != 0 ||
		                    GetEnvironmentVariableW(L"SKYSHIM_NO_PAPYRUS_TWEAKS", nullptr, 0) != 0;
		if (offFile || offEnv) {
			Log("PAPYRUS_VM=off (nopapyrusvm.txt=%d SKYSHIM_NO_PAPYRUS_VM=%d)", offFile ? 1 : 0, offEnv ? 1 : 0);
			return true;
		}
		bool ok = false;
		try {
			ok = skyshim::papyrusvm::Install(&Log, g_logDir.c_str());
		} catch (...) {
			LogNoexcept("PAPYRUS_VM=FAIL (exception while installing)");
		}
		skyshim::papyrusvm::HaltIfUnrecoverablePatchState(&Log);
		try {
			if (skyshim::papyrusvm::ShouldSkipExternalPapyrusTweaks()) {
				skyshim::plugins::SetSkipped(L"PapyrusTweaks.dll",
					"overlapping papyrusvm patches active (not a full PapyrusTweaks replacement; load external DLL for other tweaks)");
			} else if (skyshim::papyrusvm::PatchesInstallCommitted()) {
				LogNoexcept("PAPYRUS_VM PapyrusTweaks.dll not skipped (committed install without overlapping builtin patches)");
			} else if (!ok) {
				LogNoexcept("PAPYRUS_VM PapyrusTweaks.dll not skipped (install failed before commit)");
			} else {
				LogNoexcept("PAPYRUS_VM PapyrusTweaks.dll not skipped (no overlapping patch applied)");
			}
		} catch (...) {
		}
		return true;
#else
		return true;
#endif
	}

	// SSE Display Tweaks の内蔵版(src/displaytweaks。MIT)。実機での確認が残っているので、既定は off(docs\DISPLAY_TWEAKS_SPS_PLAN.md の 5.4)。
	// 入れる: ログのフォルダに displaytweaks.txt を置くか、環境変数 SKYSHIM_DISPLAY_TWEAKS を設定する。
	// kDisplayTweaksByDefault を true にすると、SSE Display Tweaks を入れている人(設定か DLL がある)では、何もしなくても入る。
	// 入れていない人のゲームは変えない。MO2 からの起動が確かめられるまで false。scripts\make_package.ps1 も、この行を読んで説明を変える。
	// 止める(こちらが優先): nodisplaytweaks.txt / SKYSHIM_NO_DISPLAY_TWEAKS。off のときは、外部の SSEDisplayTweaks.dll が今までどおり読み込まれる。
	constexpr bool kDisplayTweaksByDefault = false;
	void InstallDisplayTweaks()
	{
		std::error_code ec;
		const auto requested = [&](const wchar_t* a_file, const wchar_t* a_env) {
			return (!g_logDir.empty() && std::filesystem::exists(g_logDir / a_file, ec)) || GetEnvironmentVariableW(a_env, nullptr, 0) != 0;
		};
		const auto installed = [&] { return std::filesystem::exists(L"Data\\SKSE\\Plugins\\SSEDisplayTweaks.ini", ec) || std::filesystem::exists(L"Data\\SKSE\\Plugins\\SSEDisplayTweaks.dll", ec); };
		if (!requested(L"displaytweaks.txt", L"SKYSHIM_DISPLAY_TWEAKS") && !(kDisplayTweaksByDefault && installed())) return;
		if (requested(L"nodisplaytweaks.txt", L"SKYSHIM_NO_DISPLAY_TWEAKS")) { Log("DISPLAY_TWEAKS=off (nodisplaytweaks.txt or SKYSHIM_NO_DISPLAY_TWEAKS)"); return; }
		constexpr const wchar_t* dll = L"SSEDisplayTweaks.dll";
		// メモリを確保する登録は、ゲームのコードを書き換える前に済ませる。
		auto result = skyshim::displaytweaks::Result::kOff;
		try {
			skyshim::plugins::AddInternalListener([](skyshim::plugins::Message a_type) { skyshim::displaytweaks::OnMessage(a_type); });
			skyshim::plugins::SetSkipped(dll, "built-in Display Tweaks is active");
			result = skyshim::displaytweaks::Install(&Log);
		} catch (...) {
			Log("DISPLAY_TWEAKS=off (exception while preparing)");
		}
		if (result == skyshim::displaytweaks::Result::kOff) skyshim::plugins::ClearSkipped(dll);
		if (result == skyshim::displaytweaks::Result::kCorrupted) {
			Log("STOP: DISPLAY_TWEAKS cannot restore the game code - terminating the process");
			TerminateProcess(GetCurrentProcess(), 1);
		}
	}

	// 取り込んだ Scrambled Bugs 17(src/scrambledbugs。1.5.97 用。作者の許可を得て取り込んだもの)を、内蔵のプラグインとして登録する。
	// プラグインの読み込みの中で、DLL のプラグインより先に、元と同じ手順(SKSEPlugin_Query → SKSEPlugin_Load)で入る。co-save も DLL のときと同じ。
	// 有効なら、外部の ScrambledBugs.dll は読み込まない。
	// 止める方法: ログのフォルダに noscrambledbugs.txt を置くか、環境変数 SKYSHIM_NO_SCRAMBLED_BUGS を設定する(そのときは、外部の ScrambledBugs.dll が今までどおり読み込まれる)。
	void InstallScrambledBugs()
	{
#if defined(SKYSHIM_SCRAMBLED_BUGS)
		std::error_code ec;
		const bool offFile = !g_logDir.empty() && std::filesystem::exists(g_logDir / L"noscrambledbugs.txt", ec);
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_SCRAMBLED_BUGS", nullptr, 0) != 0;
		if (offFile || offEnv) { Log("SCRAMBLED_BUGS=off (noscrambledbugs.txt=%d SKYSHIM_NO_SCRAMBLED_BUGS=%d)", offFile ? 1 : 0, offEnv ? 1 : 0); return; }
		skyshim::scrambledbugs::Register(&Log, g_logDir.c_str());
#endif
	}

	// 取り込んだ Actor Limit Fix 5(src/actorlimitfix。1.5.97 用。作者の許可を得て取り込んだもの)を、内蔵のプラグインとして登録する(Scrambled Bugs と同じ形)。
	// 有効なら、外部の ActorLimitFix.dll は読み込まない。
	// 止める方法: ログのフォルダに noactorlimitfix.txt を置くか、環境変数 SKYSHIM_NO_ACTOR_LIMIT_FIX を設定する(そのときは、外部の ActorLimitFix.dll が今までどおり読み込まれる)。
	void InstallActorLimitFix()
	{
#if defined(SKYSHIM_ACTOR_LIMIT_FIX)
		std::error_code ec;
		const bool offFile = !g_logDir.empty() && std::filesystem::exists(g_logDir / L"noactorlimitfix.txt", ec);
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_ACTOR_LIMIT_FIX", nullptr, 0) != 0;
		if (offFile || offEnv) { Log("ACTOR_LIMIT_FIX=off (noactorlimitfix.txt=%d SKYSHIM_NO_ACTOR_LIMIT_FIX=%d)", offFile ? 1 : 0, offEnv ? 1 : 0); return; }
		skyshim::actorlimitfix::Register(&Log, g_logDir.c_str());
#endif
	}

	// SKSE Menu Framework の SDK で作ったプラグインの設定画面(src/menuframework。1.5.97 だけ)。使うプラグインが無ければ、何もしない。
	// 止める方法: ログのフォルダに nomenuframework.txt を置くか、環境変数 SKYSHIM_NO_MENU_FRAMEWORK を設定する(プラグインは動き、画面だけが出ない)。
	void InstallMenuFramework(const std::filesystem::path& gameDir)
	{
		if (PluginsDisabled()) return;
		std::error_code ec;
		const bool off = (!g_logDir.empty() && std::filesystem::exists(g_logDir / L"nomenuframework.txt", ec)) || GetEnvironmentVariableW(L"SKYSHIM_NO_MENU_FRAMEWORK", nullptr, 0) != 0;
		std::vector<std::filesystem::path> dirs{ gameDir / L"Data" / L"SKSE" / L"Plugins" };
		wchar_t extra[MAX_PATH]{};
		if (GetEnvironmentVariableW(L"SKYSHIM_PLUGIN_DIR", extra, MAX_PATH)) dirs.emplace_back(extra);
		auto result = skyshim::menuframework::Result::kOff;
		try {
			result = skyshim::menuframework::Install(&Log, g_logDir, dirs, !off);
		} catch (...) {
			Log("MENU_FRAMEWORK=off (exception while preparing)");
		}
		if (result == skyshim::menuframework::Result::kCorrupted) {
			Log("STOP: MENU_FRAMEWORK cannot restore the game code - terminating the process");
			TerminateProcess(GetCurrentProcess(), 1);
		}
	}

	void LoadPlugins(const Ver& v, const std::filesystem::path& gameDir)
	{
		const bool loadDlls = !PluginsDisabled();
		if (loadDlls) EnsureSkseLogDir();

		wchar_t extra[MAX_PATH]{};
		const bool hasExtra = GetEnvironmentVariableW(L"SKYSHIM_PLUGIN_DIR", extra, MAX_PATH) != 0;
		// ゲームの版を、SKSE の形式(上位から 8、8、12、4 ビット)に詰める。
		const std::uint32_t runtime = (v.a << 24) | (v.b << 16) | ((v.c & 0xFFF) << 4) | (v.d & 0xF);
		skyshim::plugins::LoadAll(&Log, gameDir, runtime, hasExtra ? std::filesystem::path(extra) : std::filesystem::path(), loadDlls);
	}

	// 診断: 環境変数 SKYSHIM_DUMP_IMAGE にファイルのパスを入れて起動すると、展開ずみの実行ファイルのメモリ(先頭から SizeOfImage ぶん)を
	// そのファイルに書く(ファイルの中の位置 = RVA)。Steam 版の実行ファイルは、ディスクの上ではコードが暗号化されていて読めないので、
	// 書き換え先の命令を調べるときに使う(docs\BUILD.md の 10.13)。Skyshim とプラグインがコードを書き換える前に取る。
	void DumpImageIfRequested()
	{
		wchar_t path[MAX_PATH]{};
		if (!GetEnvironmentVariableW(L"SKYSHIM_DUMP_IMAGE", path, MAX_PATH)) return;
		const auto base = reinterpret_cast<const BYTE*>(GetModuleHandleW(nullptr));
		MODULEINFO mi{};
		if (!GetModuleInformation(GetCurrentProcess(), GetModuleHandleW(nullptr), &mi, sizeof(mi))) return;
		const HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file == INVALID_HANDLE_VALUE) { Log("DUMP_IMAGE=FAIL (cannot create the file, error %lu)", GetLastError()); return; }
		std::vector<BYTE> page(0x1000);
		std::size_t       unreadable = 0;
		for (std::size_t offset = 0; offset < mi.SizeOfImage; offset += page.size()) {
			SIZE_T got = 0;
			if (!ReadProcessMemory(GetCurrentProcess(), base + offset, page.data(), page.size(), &got) || got != page.size()) {
				std::memset(page.data(), 0, page.size());  // 読めないページは 0 で埋める
				++unreadable;
			}
			DWORD written = 0;
			WriteFile(file, page.data(), static_cast<DWORD>(page.size()), &written, nullptr);
		}
		CloseHandle(file);
		Log("DUMP_IMAGE=PASS (0x%lX bytes, %zu unreadable pages)", mi.SizeOfImage, unreadable);
	}

	// Runs on the game's main thread after the exe is unpacked, before game init.
	void RuntimeInit()
	{
		std::wstring exe;
		Ver v = ExeVersion(exe);
		DumpImageIfRequested();
		Log("skyshim runtime 0.1.0 (independent runtime; not SKSE)");
		Log("RUNTIME_VERSION=%u.%u.%u.%u", v.a, v.b, v.c, v.d);
		Log("RUNTIME_LOADED_BEFORE_PAPYRUS=PASS (loaded before game main; Papyrus VM not created yet)");
		Log("RUNTIME_LOADED_BEFORE_SCALEFORM_MENU=PASS (same)");
		const bool supported = (v.a == 1 && v.b == 5 && v.c == 97) || (v.a == 1 && v.b == 7 && v.c == 104);
		if (!supported) { Log("STOP: UNSUPPORTED_RUNTIME"); return; }
		const auto gameDir = std::filesystem::path(exe).parent_path();
		if (!CheckAddressLibrary(v, gameDir)) return;
		if (!std::filesystem::exists(gameDir / "Data" / "SKSE" / "Plugins" / (v.b <= 5 ? "version-1-5-97-0.bin" : "versionlib-1-7-104-0.bin"))) { Log("STOP: Address Library must be in <game>/Data/SKSE/Plugins (CommonLib path)"); return; }
#if defined(SKYRIM_SUPPORT_AE)
		if (!(v.b >= 6)) { Log("STOP: build flavour AE does not match runtime"); return; }
#else
		if (v.b != 5) { Log("STOP: build flavour SE(1.5.x) does not match runtime"); return; }
#endif
		// CommonLib reads Data/SKSE/Plugins/<db> relative to the current directory.
		SetCurrentDirectoryW(gameDir.c_str());
		if (!skyshim::engine::Phase3Init(&Log)) return;
		InstallBugFixes();
		InstallAnimQueueFix();
		InstallPo3Tweaks();
		if (!InstallPapyrusVm()) return;
		if (!skyshim::renderperf::Install(&Log)) return;  // 計測を頼まれたときだけ、割り込みを入れる
		InstallDisplayTweaks();
		InstallActorLimitFix();  // 内蔵のプラグインは、登録の順に読み込む(DLL の名前の順と同じにしておく)
		InstallScrambledBugs();
		InstallMenuFramework(gameDir);  // プラグインより先(プラグインが取り込む DLL を、先に読み込む)
		LoadPlugins(v, gameDir);
		if (skyshim::engine::Diag()) skyshim::bugfixes::DumpState(&Log);  // 書き換え先の命令列(内蔵のものと、外部の DLL のものの見比べ用)
		// クラッシュの記録(crash-<日時>.log)。プラグインのあとに登録し、プラグインが登録した受け口があれば、そちらにも渡す。
		{
			char ver[64];
			sprintf_s(ver, "%u.%u.%u.%u", v.a, v.b, v.c, v.d);
			skyshim::crash::Install(&Log, g_logDir.c_str(), ver);
			skyshim::engine::InstallCrashDescribers();
			// .pdb の置き場所(Crash Logger と同じ Data\SKSE\Plugins。SkyrimSE.pdb を置くと、経路にゲーム本体の関数名が付く)。
			skyshim::crash::AddSymbolDir((gameDir / "Data" / "SKSE" / "Plugins").c_str());
			wchar_t extra[MAX_PATH]{};
			if (GetEnvironmentVariableW(L"SKYSHIM_PLUGIN_DIR", extra, MAX_PATH)) skyshim::crash::AddSymbolDir(extra);
		}
		// Singletons are created later by the game; poll on a worker thread (main thread must not block).
		std::thread([] { skyshim::engine::WaitForSingletons(&Log); }).detach();
	}

	using GetCmdLine_t = char* (*)();
	GetCmdLine_t g_orig = nullptr;

	char* Hook_GetNarrowWinMainCommandLine()
	{
		static bool once = false;
		if (!once) { once = true; RuntimeInit(); }
		return g_orig();
	}

	// C ランタイムの初期化(_initterm_e)。実行ファイルの起動処理が、静的な初期化(_initterm)の直前に 1 回だけ呼ぶ。
	// ここで、プラグインのプリロードを行う(実行ファイルの展開は済んでいて、ゲームのコードはまだ動いていない)。
	using InitTermE_t = int(__cdecl*)(void*, void*);
	InitTermE_t g_origInitTermE = nullptr;

	int __cdecl Hook_initterm_e(void* a_first, void* a_last)
	{
		static bool once = false;
		if (!once) { once = true; PreloadEngineFixes(); PreloadPlugins(); }
		return g_origInitTermE(a_first, a_last);
	}

	// リモートデスクトップの中では、ゲームは「リモートセッション」と判定して、すぐ終了する(終了コード 0)。
	// ゲームが GetSystemMetrics(SM_REMOTESESSION) で調べているため、その問い合わせにだけ 0(ローカル)を返す。
	using GetSystemMetrics_t = int(WINAPI*)(int);
	GetSystemMetrics_t g_origGetSystemMetrics = nullptr;

	int WINAPI Hook_GetSystemMetrics(int a_index)
	{
		if (a_index == SM_REMOTESESSION) return 0;
		return g_origGetSystemMetrics(a_index);
	}

	// 実行ファイルの取り込み表の中の、指定した関数を差し替える。差し替え前の関数を返す(無ければ nullptr)。
	// a_module が nullptr なら、ゲームの実行ファイル。
	void* PatchIAT(const char* a_dll, const char* a_func, void* a_new, void* a_module = nullptr)
	{
		auto base = static_cast<BYTE*>(a_module ? a_module : GetModuleHandleW(nullptr));
		auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
		auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
		if (!dir.VirtualAddress) return nullptr;
		for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name; ++d) {
			if (_stricmp(reinterpret_cast<char*>(base + d->Name), a_dll) != 0) continue;
			auto thunk = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
			auto orig = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
			for (; orig->u1.AddressOfData; ++orig, ++thunk) {
				if (IMAGE_SNAP_BY_ORDINAL64(orig->u1.Ordinal)) continue;
				auto ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + orig->u1.AddressOfData);
				if (strcmp(ibn->Name, a_func) != 0) continue;
				DWORD old;
				if (!VirtualProtect(&thunk->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) return nullptr;
				auto prev = reinterpret_cast<void*>(thunk->u1.Function);
				thunk->u1.Function = reinterpret_cast<ULONGLONG>(a_new);
				VirtualProtect(&thunk->u1.Function, sizeof(void*), old, &old);
				return prev;
			}
		}
		return nullptr;
	}

	using SHGetFolderPathA_t = HRESULT(WINAPI*)(HWND, int, HANDLE, DWORD, LPSTR);
	SHGetFolderPathA_t g_origSHGetFolderPathA = nullptr;

	HRESULT WINAPI Hook_SHGetFolderPathA(HWND a_window, int a_folder, HANDLE a_token, DWORD a_flags, LPSTR a_path)
	{
		const int id = a_folder & 0xFF;
		if (id == CSIDL_PERSONAL || id == CSIDL_LOCAL_APPDATA) {
			const auto dir = skyshim::TestUserDir(id == CSIDL_PERSONAL ? L"Documents" : L"AppData");
			if (!dir.empty() && WideCharToMultiByte(CP_ACP, 0, dir.c_str(), -1, a_path, MAX_PATH, nullptr, nullptr)) return S_OK;
		}
		return g_origSHGetFolderPathA(a_window, a_folder, a_token, a_flags, a_path);
	}

	HRESULT WINAPI Hook_SHGetFolderPathW(HWND a_window, int a_folder, HANDLE a_token, DWORD a_flags, LPWSTR a_path)
	{
		const int id = a_folder & 0xFF;
		if (id == CSIDL_PERSONAL || id == CSIDL_LOCAL_APPDATA) {
			const auto dir = skyshim::TestUserDir(id == CSIDL_PERSONAL ? L"Documents" : L"AppData");
			if (!dir.empty() && wcscpy_s(a_path, MAX_PATH, dir.c_str()) == 0) return S_OK;
		}
		return SHGetFolderPathW(a_window, a_folder, a_token, a_flags, a_path);
	}

	HRESULT WINAPI Hook_SHGetKnownFolderPath(REFKNOWNFOLDERID a_id, DWORD a_flags, HANDLE a_token, PWSTR* a_path)
	{
		const bool documents = a_id == FOLDERID_Documents;
		if (documents || a_id == FOLDERID_LocalAppData) {
			const auto dir = skyshim::TestUserDir(documents ? L"Documents" : L"AppData").wstring();
			const auto size = (dir.size() + 1) * sizeof(wchar_t);
			// 呼び出し側が CoTaskMemFree で解放する。
			if (auto* const out = dir.empty() ? nullptr : static_cast<wchar_t*>(CoTaskMemAlloc(size))) {
				memcpy(out, dir.c_str(), size);
				*a_path = out;
				return S_OK;
			}
		}
		return SHGetKnownFolderPath(a_id, a_flags, a_token, a_path);
	}

	bool HookIAT()
	{
		if (!skyshim::TestUserDir(L"Documents").empty()) {
			g_origSHGetFolderPathA = static_cast<SHGetFolderPathA_t>(PatchIAT("SHELL32.dll", "SHGetFolderPathA", reinterpret_cast<void*>(&Hook_SHGetFolderPathA)));
			Log("USER_DIR=%s", g_origSHGetFolderPathA ? "PASS (test folder)" : "FAIL (SHGetFolderPathA not imported)");
			if (!g_origSHGetFolderPathA) TerminateProcess(GetCurrentProcess(), 2);  // 利用者のセーブと ini に触れないよう、ここで止める
		}
		g_origGetSystemMetrics = static_cast<GetSystemMetrics_t>(PatchIAT("USER32.dll", "GetSystemMetrics", reinterpret_cast<void*>(&Hook_GetSystemMetrics)));
		Log("REMOTE_SESSION_HIDE=%s", g_origGetSystemMetrics ? "PASS (GetSystemMetrics hooked)" : "SKIPPED (not imported)");
		g_origInitTermE = static_cast<InitTermE_t>(PatchIAT("api-ms-win-crt-runtime-l1-1-0.dll", "_initterm_e", reinterpret_cast<void*>(&Hook_initterm_e)));
		Log("PLUGIN_PRELOAD_HOOK=%s", g_origInitTermE ? "PASS (_initterm_e hooked)" : "SKIPPED (not imported)");
		auto base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
		auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
		auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
		if (!dir.VirtualAddress) return false;
		for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name; ++d) {
			if (_stricmp(reinterpret_cast<char*>(base + d->Name), "api-ms-win-crt-runtime-l1-1-0.dll") != 0) continue;
			auto thunk = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
			auto orig = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
			for (; orig->u1.AddressOfData; ++orig, ++thunk) {
				if (IMAGE_SNAP_BY_ORDINAL64(orig->u1.Ordinal)) continue;
				auto ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + orig->u1.AddressOfData);
				if (strcmp(ibn->Name, "_get_narrow_winmain_command_line") != 0) continue;
				DWORD old;
				if (!VirtualProtect(&thunk->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) return false;
				g_orig = reinterpret_cast<GetCmdLine_t>(thunk->u1.Function);
				thunk->u1.Function = reinterpret_cast<ULONGLONG>(&Hook_GetNarrowWinMainCommandLine);
				VirtualProtect(&thunk->u1.Function, sizeof(void*), old, &old);
				return true;
			}
		}
		return false;
	}
}

bool skyshim::engine::GameInForeground()
{
	DWORD      pid = 0;
	const HWND window = GetForegroundWindow();
	if (!window) return false;
	GetWindowThreadProcessId(window, &pid);
	return pid == GetCurrentProcessId();
}

namespace skyshim
{
	void RedirectUserDir(void* a_module)
	{
		if (TestUserDir(L"Documents").empty()) return;
		if (!g_origSHGetFolderPathA) return;
		PatchIAT("SHELL32.dll", "SHGetFolderPathA", reinterpret_cast<void*>(&Hook_SHGetFolderPathA), a_module);
		PatchIAT("SHELL32.dll", "SHGetFolderPathW", reinterpret_cast<void*>(&Hook_SHGetFolderPathW), a_module);
		PatchIAT("SHELL32.dll", "SHGetKnownFolderPath", reinterpret_cast<void*>(&Hook_SHGetKnownFolderPath), a_module);
	}
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID)
{
	if (reason == DLL_PROCESS_ATTACH) {
		g_self = h;
		DisableThreadLibraryCalls(h);
		OpenLog();
		AddVectoredExceptionHandler(1, CrashLogger);
		Log("DllMain attach; IAT hook %s", HookIAT() ? "installed" : "FAILED");
		// Crash Logger SSE 1.25.0 は、読み込まれている DLL のパスに ASCII 以外の文字(日本語のフォルダ名など)があると、
		// クラッシュの記録の途中で「bad conversion」になり、136 バイトの記録しか書けない(問題 46)。その場所に置かれていたら、知らせる。
		{
			wchar_t self[MAX_PATH]{};
			GetModuleFileNameW(h, self, MAX_PATH);
			bool nonAscii = false;
			for (const wchar_t* p = self; *p; ++p) nonAscii |= (*p > 0x7F);
			if (nonAscii) Log("WARNING: skyshim.dll is in a folder whose path has non-ASCII characters. Crash Logger SSE cannot write its crash logs then (it stops at 'bad conversion'); move the Skyshim folder to an ASCII-only path. Skyshim's own crash-*.log is not affected.");
		}
	}
	return TRUE;
}
