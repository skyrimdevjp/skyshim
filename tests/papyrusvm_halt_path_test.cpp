// 復元不能停止経路: 子プロセスで本体と同じ HaltIfUnrecoverablePatchState を実行する。
#include "papyrusvm/papyrusvm.h"
#include "papyrusvm/unrecoverable_state.h"

#include <Windows.h>

#include <cstdio>
#include <cstdlib>

namespace
{
	int g_failures = 0;

	void Check(bool a_ok, const char* a_msg)
	{
		if (!a_ok) {
			std::fprintf(stderr, "FAIL: %s\n", a_msg);
			++g_failures;
		}
	}

	void RunChildHalt()
	{
		wchar_t exe[MAX_PATH]{};
		Check(GetModuleFileNameW(nullptr, exe, MAX_PATH) != 0, "module path");
		Check(SetEnvironmentVariableW(L"SKYSHIM_HALT_TEST_CHILD", L"1"), "set child env");

		STARTUPINFOW        si{};
		PROCESS_INFORMATION pi{};
		si.cb = sizeof(si);
		const BOOL created = CreateProcessW(exe, nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
		SetEnvironmentVariableW(L"SKYSHIM_HALT_TEST_CHILD", nullptr);
		Check(created, "spawn child");

		const DWORD wait = WaitForSingleObject(pi.hProcess, 15000);
		DWORD       exitCode = 0xFFFFFFFF;
		if (wait == WAIT_OBJECT_0) {
			GetExitCodeProcess(pi.hProcess, &exitCode);
		}
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		Check(wait == WAIT_OBJECT_0, "child finished");
		Check(exitCode == 1, "child exit code 1 (TerminateProcess)");
	}
}

int main()
{
	if (GetEnvironmentVariableW(L"SKYSHIM_HALT_TEST_CHILD", nullptr, 0) != 0) {
		skyshim::papyrusvm::test::SetUnrecoverablePatchStateForHaltPath(true);
		skyshim::papyrusvm::HaltIfUnrecoverablePatchState(nullptr);
		return 99;
	}

	RunChildHalt();

	if (g_failures == 0) {
		std::printf("papyrusvm_halt_path_test: PASS\n");
		return EXIT_SUCCESS;
	}
	std::printf("papyrusvm_halt_path_test: FAIL (%d)\n", g_failures);
	return EXIT_FAILURE;
}