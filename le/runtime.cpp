// Skyshim LE の入口。TESV.exe(Skyrim 1.9.32、32 ビット)に注入され、WinMain の前に初期化する。
//
// 仕組み(SKSE 1.7.3 の Steam 用ローダー skse_steam_loader と同じ):
//   1. ローダーが、一時停止した TESV.exe にこの DLL を読み込ませる(DllMain)。
//   2. DllMain で、実行ファイルの取り込み表(IAT)の GetSystemTimeAsFileTime と GetStartupInfoA を差し替える。
//      これらは C ランタイムの初期化で、WinMain より前に呼ばれる。Steam 版(.bind セクションあり)では、
//      ゲーム本体のコードが復号されたあとに呼ばれるので、この時点で本体のコードに触ってよい。
//   3. 最初の呼び出しで、WinMain を呼ぶ命令(0x00F56831 の call)の飛び先を、この DLL の OnWinMain に書き換える。
//   4. OnWinMain が、WinMain の前に初期化(engine::Init)を行い、元の WinMain を呼ぶ。
// また、GetCommandLineA も差し替え、最初の呼び出し(C ランタイムの初期化の途中。静的な初期化子より前)で、
// preload::Run(SKSE のメモリーの設定、取り込んだ Crash Fixes の初期化前の修正、プラグインのプリロード)を行う。
#include "engine.h"
#include "preload.h"

#include <windows.h>
#include <intrin.h>
#include <shlobj.h>
#include <psapi.h>
#include <share.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

#pragma comment(lib, "version.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "psapi.lib")

namespace
{
	FILE*   g_log = nullptr;
	HMODULE g_self = nullptr;

	// 1.9.32.0.8 の固定アドレス(SKSE 1.7.3 の loader_common/IdentifyEXE.cpp)。Steam 版も非 Steam 版も同じ。
	constexpr std::uintptr_t kWinMainCall = 0x00F56831;  // call WinMain(E8 + rel32)
	constexpr std::uintptr_t kImageBase = 0x00400000;    // TESV.exe はこの固定ベースで、ASLR 無し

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
		if (FAILED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs))) return;
		auto dir = std::filesystem::path(docs) / L"My Games" / L"Skyrim" / L"Skyshim";
		std::error_code ec;
		std::filesystem::create_directories(dir, ec);
		g_log = _wfsopen((dir / L"skyshim.log").c_str(), L"w", _SH_DENYWR);

		// 診断行は、普段は出さない(SE 版と同じ)。diag.txt か環境変数 SKYSHIM_DIAG で有効にする。
		const bool diagFile = std::filesystem::exists(dir / L"diag.txt", ec);
		const bool diagEnv = GetEnvironmentVariableW(L"SKYSHIM_DIAG", nullptr, 0) != 0;
		skyshim::le::engine::SetDiag(diagFile || diagEnv);
		Log("DIAG=%s (diag.txt=%d SKYSHIM_DIAG=%d)", (diagFile || diagEnv) ? "on" : "off", diagFile ? 1 : 0, diagEnv ? 1 : 0);
	}

	// スタックの中の、ゲームと Skyshim のコードへの戻り先らしい値を記録する(最大 24 個)。
	void LogStack(const std::uintptr_t* a_stack)
	{
		const auto game = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
		const auto self = reinterpret_cast<std::uintptr_t>(g_self);
		MODULEINFO gi{}, si{};
		GetModuleInformation(GetCurrentProcess(), reinterpret_cast<HMODULE>(game), &gi, sizeof(gi));
		GetModuleInformation(GetCurrentProcess(), g_self, &si, sizeof(si));
		int logged = 0;
		for (int i = 0; i < 256 && logged < 24; ++i) {
			std::uintptr_t v = 0;
			__try { v = a_stack[i]; } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
			if (v >= game && v < game + gi.SizeOfImage) { Log("  STACK[%d] TESV.exe+0x%lX", i, static_cast<unsigned long>(v - game)); ++logged; }
			else if (v >= self && v < self + si.SizeOfImage) { Log("  STACK[%d] skyshim_le.dll+0x%lX", i, static_cast<unsigned long>(v - self)); ++logged; }
		}
	}

	// 致命的な例外の位置(モジュール + オフセット)と、スタックの中の戻り先を記録する(SE 版の CrashLogger と同じ)。
	LONG CALLBACK CrashLogger(EXCEPTION_POINTERS* a_ep)
	{
		const DWORD code = a_ep->ExceptionRecord->ExceptionCode;
		// 重大度が「エラー」(0xC0000000 以上)の例外はすべて記録する(ヒープの破損 0xC0000374 なども残すため)。
		// C++ の例外(0xE06D7363)やデバッグ出力の通知は対象外。
		if ((code & 0xF0000000) != 0xC0000000) return EXCEPTION_CONTINUE_SEARCH;
		auto addr = reinterpret_cast<const void*>(a_ep->ExceptionRecord->ExceptionAddress);
		HMODULE mod = nullptr;
		char    name[MAX_PATH]{};
		if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(addr), &mod))
			GetModuleFileNameA(mod, name, MAX_PATH);
		Log("EXCEPTION code=%08lX addr=%p module=%s +0x%lX thread=%lu", code, addr, name,
			static_cast<unsigned long>(reinterpret_cast<const char*>(addr) - reinterpret_cast<const char*>(mod)), GetCurrentThreadId());
		LogStack(reinterpret_cast<const std::uintptr_t*>(a_ep->ContextRecord->Esp));
		return EXCEPTION_CONTINUE_SEARCH;
	}

	// 診断: ゲームが例外なしに終了したとき、誰が終了させたかを残す(ExitProcess / TerminateProcess の取り込み表を差し替える)。
	using ExitProcess_t = void(WINAPI*)(UINT);
	using TerminateProcess_t = BOOL(WINAPI*)(HANDLE, UINT);
	ExitProcess_t      g_origExitProcess = nullptr;
	TerminateProcess_t g_origTerminateProcess = nullptr;

	void WINAPI Hook_ExitProcess(UINT a_code)
	{
		std::uintptr_t marker = 0;
		Log("PROCESS_EXIT ExitProcess code=%u thread=%lu caller=%p", a_code, GetCurrentThreadId(), _ReturnAddress());
		LogStack(&marker);
		g_origExitProcess(a_code);
	}

	BOOL WINAPI Hook_TerminateProcess(HANDLE a_process, UINT a_code)
	{
		if (a_process == GetCurrentProcess() || GetProcessId(a_process) == GetCurrentProcessId()) {
			std::uintptr_t marker = 0;
			Log("PROCESS_EXIT TerminateProcess code=%u thread=%lu caller=%p", a_code, GetCurrentThreadId(), _ReturnAddress());
			LogStack(&marker);
		}
		return g_origTerminateProcess(a_process, a_code);
	}

	struct Ver { unsigned a{}, b{}, c{}, d{}; };

	// 実行ファイルの版(リソースの FileVersion。LE は固定情報の方にも 1.9.32.0 が入っている)。
	Ver ExeVersion(std::wstring& a_exePath)
	{
		wchar_t p[MAX_PATH]{};
		GetModuleFileNameW(nullptr, p, MAX_PATH);
		a_exePath = p;
		Ver   v;
		DWORD h = 0, sz = GetFileVersionInfoSizeW(p, &h);
		if (!sz) return v;
		std::string buf(sz, '\0');
		if (!GetFileVersionInfoW(p, 0, sz, buf.data())) return v;
		VS_FIXEDFILEINFO* fi = nullptr;
		UINT              len = 0;
		if (VerQueryValueW(buf.data(), L"\\", reinterpret_cast<void**>(&fi), &len) && fi) {
			v.a = HIWORD(fi->dwFileVersionMS); v.b = LOWORD(fi->dwFileVersionMS);
			v.c = HIWORD(fi->dwFileVersionLS); v.d = LOWORD(fi->dwFileVersionLS);
		}
		return v;
	}

	// 実行ファイルに指定の名前のセクションがあるか(Steam 版は ".bind" を持つ。SKSE の IsSteamImage と同じ判定)。
	bool HasSection(const char* a_name)
	{
		auto base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
		auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
		auto nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
		auto sec = IMAGE_FIRST_SECTION(nt);
		for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i)
			if (strncmp(reinterpret_cast<const char*>(sec[i].Name), a_name, IMAGE_SIZEOF_SHORT_NAME) == 0) return true;
		return false;
	}

	// 実行ファイルの取り込み表(IAT)の、指定した関数の項目を差し替える。差し替え前の値を返す(無ければ nullptr)。32 ビット版。
	void* PatchIAT(const char* a_dll, const char* a_func, void* a_new)
	{
		auto  base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
		auto  dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
		auto  nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
		auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
		if (!dir.VirtualAddress) return nullptr;
		for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name; ++d) {
			if (_stricmp(reinterpret_cast<char*>(base + d->Name), a_dll) != 0) continue;
			auto thunk = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + d->FirstThunk);
			auto orig = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
			for (; orig->u1.AddressOfData; ++orig, ++thunk) {
				if (IMAGE_SNAP_BY_ORDINAL32(orig->u1.Ordinal)) continue;
				auto ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + orig->u1.AddressOfData);
				if (strcmp(ibn->Name, a_func) != 0) continue;
				DWORD old;
				if (!VirtualProtect(&thunk->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) return nullptr;
				auto prev = reinterpret_cast<void*>(thunk->u1.Function);
				thunk->u1.Function = reinterpret_cast<DWORD>(a_new);
				VirtualProtect(&thunk->u1.Function, sizeof(void*), old, &old);
				return prev;
			}
		}
		return nullptr;
	}

	// ---- WinMain の差し替え ----

	using WinMain_t = int(WINAPI*)(HINSTANCE, HINSTANCE, LPSTR, int);
	WinMain_t g_originalWinMain = nullptr;
	bool      g_winMainHooked = false;

	// ゲームの WinMain の前に、ゲームのメインスレッドで呼ばれる。
	int WINAPI OnWinMain(HINSTANCE a_inst, HINSTANCE a_prev, LPSTR a_cmd, int a_show)
	{
		std::wstring exe;
		const Ver    v = ExeVersion(exe);
		const bool   steam = HasSection(".bind");
		Log("skyshim_le runtime 0.1.0 (independent runtime for Skyrim LE; not SKSE)");
		Log("RUNTIME_VERSION=%u.%u.%u.%u image=%s base=%p", v.a, v.b, v.c, v.d, steam ? "steam" : "normal", GetModuleHandleW(nullptr));
		Log("RUNTIME_LOADED_BEFORE_PAPYRUS=PASS (before WinMain; Papyrus VM not created yet)");
		Log("RUNTIME_LOADED_BEFORE_SCALEFORM_MENU=PASS (same)");
		const bool supported = (v.a == 1 && v.b == 9 && v.c == 32);
		if (!supported) {
			Log("STOP: UNSUPPORTED_RUNTIME (expected 1.9.32)");
		} else if (reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)) != kImageBase) {
			Log("STOP: unexpected image base (fixed addresses assume 0x00400000)");
		} else {
			skyshim::le::engine::Init(&Log);
		}
		return g_originalWinMain(a_inst, a_prev, a_cmd, a_show);
	}

	// 展開後の最初の呼び出しで、call WinMain の飛び先を書き換える。失敗したら(まだ展開前など)次の呼び出しでもう一度試す。
	void InstallWinMainHook(const char* a_from)
	{
		if (g_winMainHooked) return;
		__try {
			auto* p = reinterpret_cast<unsigned char*>(kWinMainCall);
			if (p[0] != 0xE8) { Log("WINMAIN_HOOK retry from %s (byte at %p is %02X, not E8 yet)", a_from, p, p[0]); return; }
			const auto rel = *reinterpret_cast<std::int32_t*>(p + 1);
			g_originalWinMain = reinterpret_cast<WinMain_t>(kWinMainCall + 5 + rel);
			DWORD old;
			if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) { Log("WINMAIN_HOOK=FAIL VirtualProtect %lu", GetLastError()); return; }
			*reinterpret_cast<std::int32_t*>(p + 1) = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&OnWinMain) - (kWinMainCall + 5));
			VirtualProtect(p, 5, old, &old);
			FlushInstructionCache(GetCurrentProcess(), p, 5);
			g_winMainHooked = true;
			Log("WINMAIN_HOOK=PASS from=%s site=%p original WinMain=%p", a_from, p, reinterpret_cast<void*>(g_originalWinMain));
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			Log("WINMAIN_HOOK retry from %s (site not readable yet)", a_from);
		}
	}

	using GetSystemTimeAsFileTime_t = void(WINAPI*)(LPFILETIME);
	using GetStartupInfoA_t = void(WINAPI*)(LPSTARTUPINFOA);
	using GetSystemMetrics_t = int(WINAPI*)(int);
	GetSystemTimeAsFileTime_t g_origGetSystemTimeAsFileTime = nullptr;
	GetStartupInfoA_t         g_origGetStartupInfoA = nullptr;
	GetSystemMetrics_t        g_origGetSystemMetrics = nullptr;
	using GetCommandLineA_t = LPSTR(WINAPI*)();
	GetCommandLineA_t         g_origGetCommandLineA = nullptr;  // ゲームのフォルダの d3dx9_42.dll(プリローダー)が先に差し替えていれば、そちらの関数
	bool                      g_preloadDone = false;

	void WINAPI Hook_GetSystemTimeAsFileTime(LPFILETIME a_time)
	{
		InstallWinMainHook("GetSystemTimeAsFileTime");
		g_origGetSystemTimeAsFileTime(a_time);
	}

	void WINAPI Hook_GetStartupInfoA(LPSTARTUPINFOA a_info)
	{
		InstallWinMainHook("GetStartupInfoA");
		g_origGetStartupInfoA(a_info);
	}

	// C ランタイムの初期化(静的な初期化子より前)で呼ばれる。SKSE Plugin Preloader と同じ時点。
	LPSTR WINAPI Hook_GetCommandLineA()
	{
		if (!g_preloadDone) {
			g_preloadDone = true;
			std::wstring exe;
			const Ver    v = ExeVersion(exe);
			if (v.a == 1 && v.b == 9 && v.c == 32 && reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)) == kImageBase)
				skyshim::le::preload::Run(&Log);
			else
				Log("PRELOAD=off (runtime %u.%u.%u.%u is not 1.9.32 or the image base is not 0x00400000)", v.a, v.b, v.c, v.d);
		}
		return g_origGetCommandLineA();
	}

	// リモートデスクトップの中でもゲームが終了しないように、SM_REMOTESESSION の問い合わせにだけ 0 を返す(SE 版と同じ)。
	int WINAPI Hook_GetSystemMetrics(int a_index)
	{
		if (a_index == SM_REMOTESESSION) return 0;
		return g_origGetSystemMetrics(a_index);
	}

	bool HookImports()
	{
		g_origGetSystemTimeAsFileTime = static_cast<GetSystemTimeAsFileTime_t>(PatchIAT("KERNEL32.dll", "GetSystemTimeAsFileTime", reinterpret_cast<void*>(&Hook_GetSystemTimeAsFileTime)));
		g_origGetStartupInfoA = static_cast<GetStartupInfoA_t>(PatchIAT("KERNEL32.dll", "GetStartupInfoA", reinterpret_cast<void*>(&Hook_GetStartupInfoA)));
		g_origGetSystemMetrics = static_cast<GetSystemMetrics_t>(PatchIAT("USER32.dll", "GetSystemMetrics", reinterpret_cast<void*>(&Hook_GetSystemMetrics)));
		g_origGetCommandLineA = static_cast<GetCommandLineA_t>(PatchIAT("KERNEL32.dll", "GetCommandLineA", reinterpret_cast<void*>(&Hook_GetCommandLineA)));
		g_origExitProcess = static_cast<ExitProcess_t>(PatchIAT("KERNEL32.dll", "ExitProcess", reinterpret_cast<void*>(&Hook_ExitProcess)));
		g_origTerminateProcess = static_cast<TerminateProcess_t>(PatchIAT("KERNEL32.dll", "TerminateProcess", reinterpret_cast<void*>(&Hook_TerminateProcess)));
		Log("IAT_HOOK GetSystemTimeAsFileTime=%d GetStartupInfoA=%d GetSystemMetrics=%d GetCommandLineA=%d ExitProcess=%d TerminateProcess=%d",
			g_origGetSystemTimeAsFileTime ? 1 : 0, g_origGetStartupInfoA ? 1 : 0, g_origGetSystemMetrics ? 1 : 0, g_origGetCommandLineA ? 1 : 0,
			g_origExitProcess ? 1 : 0, g_origTerminateProcess ? 1 : 0);
		return g_origGetSystemTimeAsFileTime || g_origGetStartupInfoA;
	}
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID a_reserved)
{
	if (reason == DLL_PROCESS_ATTACH) {
		g_self = h;
		DisableThreadLibraryCalls(h);
		OpenLog();
		AddVectoredExceptionHandler(1, CrashLogger);
		Log("DllMain attach; import hooks %s", HookImports() ? "installed" : "FAILED");
	} else if (reason == DLL_PROCESS_DETACH) {
		// ExitProcess による終了では呼ばれ、TerminateProcess では呼ばれない(どちらで終わったかの手がかり)。
		Log("DllMain detach (process %s)", a_reserved ? "exiting" : "unloading this DLL");
	}
	return TRUE;
}
