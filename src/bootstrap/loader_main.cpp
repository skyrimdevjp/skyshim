// skyshim_loader: start SkyrimSE.exe suspended, inject skyshim.dll, resume.
// usage: skyshim_loader.exe [<game dir>]   (default: current directory)
#include <windows.h>
#include <cstdio>
#include <string>

static bool Inject(HANDLE a_proc, const std::wstring& a_dll)
{
	const SIZE_T bytes = (a_dll.size() + 1) * sizeof(wchar_t);
	void* remote = VirtualAllocEx(a_proc, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (!remote || !WriteProcessMemory(a_proc, remote, a_dll.c_str(), bytes, nullptr)) return false;

	auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
	HANDLE th = CreateRemoteThread(a_proc, nullptr, 0, load, remote, 0, nullptr);
	if (!th) return false;
	// Wait until LoadLibrary (including DllMain) has finished; 60 s for slow machines. If it has not finished, fail
	// (the caller terminates the game) and keep the remote path buffer, which the thread may still be using.
	// Previously the wait result was ignored and STILL_ACTIVE (259) from a running thread was taken as success.
	// (Keep comments in this file ASCII: it is compiled without /utf-8.)
	const DWORD wait = WaitForSingleObject(th, 60000);
	if (wait != WAIT_OBJECT_0) {
		wprintf(L"inject: LoadLibrary did not finish (wait result %lu)\n", wait);
		CloseHandle(th);
		return false;
	}
	DWORD code = 0;
	const bool gotCode = GetExitCodeThread(th, &code) != FALSE;  // truncated HMODULE; 0 => LoadLibrary failed
	CloseHandle(th);
	VirtualFreeEx(a_proc, remote, 0, MEM_RELEASE);
	return gotCode && code != 0 && code != STILL_ACTIVE;
}

int wmain(int argc, wchar_t** argv)
{
	wchar_t self[MAX_PATH]{};
	GetModuleFileNameW(nullptr, self, MAX_PATH);
	std::wstring dllPath = self;
	dllPath = dllPath.substr(0, dllPath.find_last_of(L"\\/") + 1) + L"skyshim.dll";

	std::wstring gameDir = argc > 1 ? argv[1] : L".";
	wchar_t full[MAX_PATH]{};
	GetFullPathNameW(gameDir.c_str(), MAX_PATH, full, nullptr);
	gameDir = full;
	const std::wstring exe = gameDir + L"\\SkyrimSE.exe";

	{  // Diagnostic: what the launcher (e.g. MO2) actually passed, next to the loader exe.
		wchar_t cwd[MAX_PATH]{};
		GetCurrentDirectoryW(MAX_PATH, cwd);
		std::wstring logPath = dllPath.substr(0, dllPath.find_last_of(L"\\/") + 1) + L"loader.log";
		if (FILE* f = _wfopen(logPath.c_str(), L"w, ccs=UTF-8")) {
			fwprintf(f, L"argc=%d\narg1=%s\ncwd=%s\nexe=%s\n", argc, argc > 1 ? argv[1] : L"(none)", cwd, exe.c_str());
			fclose(f);
		}
	}

	if (GetFileAttributesW(dllPath.c_str()) == INVALID_FILE_ATTRIBUTES) { wprintf(L"missing %s\n", dllPath.c_str()); return 2; }

	// Steam requires the app id when not launched by Steam.
	if (GetFileAttributesW((gameDir + L"\\steam_appid.txt").c_str()) == INVALID_FILE_ATTRIBUTES)
		SetEnvironmentVariableW(L"SteamAppId", L"489830");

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
	// Stay alive until the game exits: a mod manager (MO2) tears down its VFS when the launched process ends.
	WaitForSingleObject(pi.hProcess, INFINITE);
	CloseHandle(pi.hProcess);
	return 0;
}
