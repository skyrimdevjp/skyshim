// skyshim_loader_le: TESV.exe(Skyrim LE、32 ビット)を一時停止した状態で起動し、skyshim_le.dll を読み込ませてから再開する。
// 使い方: skyshim_loader_le.exe [<ゲームのフォルダ>]   (省略時は作業フォルダ。MO2 の「Start in」で指定する)
// SE 版のローダー(src/bootstrap/loader_main.cpp)と同じ考え方。違いは 32 ビットであることと、DLL の名前だけ。
#include <windows.h>
#include <cstdio>
#include <string>

static bool Inject(HANDLE a_proc, const std::wstring& a_dll)
{
	const SIZE_T bytes = (a_dll.size() + 1) * sizeof(wchar_t);
	void* remote = VirtualAllocEx(a_proc, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (!remote || !WriteProcessMemory(a_proc, remote, a_dll.c_str(), bytes, nullptr)) return false;

	// kernel32 は全プロセスで同じアドレスに読み込まれるので、自分の LoadLibraryW のアドレスを相手でも使える。
	auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
	HANDLE th = CreateRemoteThread(a_proc, nullptr, 0, load, remote, 0, nullptr);
	if (!th) return false;
	// DLL の読み込み(DllMain の初期化を含む)が終わるまで待つ。遅い環境を考えて 60 秒。
	// 終わらなければ失敗とする(呼び出し元がゲームを終了させる)。そのときは、相手のスレッドがまだ使っているかもしれないので、
	// 書き込んだパスのメモリは解放しない。以前は待機の結果を見ず、まだ動いているスレッドの値(STILL_ACTIVE = 259)を成功と取り違えていた。
	const DWORD wait = WaitForSingleObject(th, 60000);
	if (wait != WAIT_OBJECT_0) {
		wprintf(L"inject: LoadLibrary did not finish (wait result %lu)\n", wait);
		CloseHandle(th);
		return false;
	}
	DWORD code = 0;
	const bool gotCode = GetExitCodeThread(th, &code) != FALSE;  // 32 ビットでは HMODULE がそのまま入る。0 なら LoadLibrary の失敗
	CloseHandle(th);
	VirtualFreeEx(a_proc, remote, 0, MEM_RELEASE);
	return gotCode && code != 0 && code != STILL_ACTIVE;
}

int wmain(int argc, wchar_t** argv)
{
	wchar_t self[MAX_PATH]{};
	GetModuleFileNameW(nullptr, self, MAX_PATH);
	std::wstring dllPath = self;
	dllPath = dllPath.substr(0, dllPath.find_last_of(L"\\/") + 1) + L"skyshim_le.dll";

	std::wstring gameDir = argc > 1 ? argv[1] : L".";
	wchar_t full[MAX_PATH]{};
	GetFullPathNameW(gameDir.c_str(), MAX_PATH, full, nullptr);
	gameDir = full;
	const std::wstring exe = gameDir + L"\\TESV.exe";

	{  // 診断: 起動元(MO2 など)が実際に渡した引数と作業フォルダを、ローダーと同じフォルダに書く。
		wchar_t cwd[MAX_PATH]{};
		GetCurrentDirectoryW(MAX_PATH, cwd);
		std::wstring logPath = dllPath.substr(0, dllPath.find_last_of(L"\\/") + 1) + L"loader_le.log";
		if (FILE* f = _wfopen(logPath.c_str(), L"w, ccs=UTF-8")) {
			fwprintf(f, L"argc=%d\narg1=%s\ncwd=%s\nexe=%s\n", argc, argc > 1 ? argv[1] : L"(none)", cwd, exe.c_str());
			fclose(f);
		}
	}

	if (GetFileAttributesW(dllPath.c_str()) == INVALID_FILE_ATTRIBUTES) { wprintf(L"missing %s\n", dllPath.c_str()); return 2; }
	if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) { wprintf(L"missing %s\n", exe.c_str()); return 5; }

	// Steam 版の TESV.exe は、Steam から起動されていないと App ID を要求する。
	if (GetFileAttributesW((gameDir + L"\\steam_appid.txt").c_str()) == INVALID_FILE_ATTRIBUTES)
		SetEnvironmentVariableW(L"SteamAppId", L"72850");

	STARTUPINFOW si{ sizeof(si) };
	PROCESS_INFORMATION pi{};
	std::wstring cmd = L"\"" + exe + L"\"";
	if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, gameDir.c_str(), &si, &pi)) {
		wprintf(L"CreateProcess failed: %lu\n", GetLastError());
		return 3;
	}
	if (!Inject(pi.hProcess, dllPath)) {
		wprintf(L"inject failed\n");
		TerminateProcess(pi.hProcess, 1);
		return 4;
	}
	ResumeThread(pi.hThread);
	CloseHandle(pi.hThread);
	// ゲームが終わるまで待つ(MO2 は、起動したプロセスが終わると仮想ファイルシステムを閉じるため)。
	WaitForSingleObject(pi.hProcess, INFINITE);
	CloseHandle(pi.hProcess);
	return 0;
}
