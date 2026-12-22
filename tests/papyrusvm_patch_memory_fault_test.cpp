#include "papyrusvm/patch_memory_win.h"
#include "papyrusvm/patch_write_policy.h"

#include <Windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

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
}

int main()
{
	using namespace skyshim::papyrusvm::patchmemory;
	using skyshim::papyrusvm::patchwrite::ApplyOutcome;

	const std::uint8_t kPatch[] = { 0x90, 0x90, 0x90, 0x90, 0x90 };
	void*              mem = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	Check(mem != nullptr, "VirtualAlloc");
	const auto addr = reinterpret_cast<std::uintptr_t>(mem);

	std::uint32_t protSave{};
	Check(CapturePageProtection(addr, &protSave), "capture protect");

	auto testFailure = [&](test::InjectFailure a_inj, WriteFailure a_expect, WriteIntent a_intent, bool a_unrec, bool a_installFail) {
		test::ClearInjectFailure();
		test::SetInjectFailure(a_inj);
		bool unrec = false;
		bool instFail = false;
		const auto outcome = WriteSpan(addr, kPatch, a_intent, protSave, nullptr, "fault_test");
		ApplyOutcome(outcome, a_intent, unrec, instFail);
		Check(!outcome.ok && outcome.failure == a_expect, "failure kind");
		Check(unrec == a_unrec, "unrecoverable flag");
		Check(instFail == a_installFail, "install failed flag");
		test::ClearInjectFailure();
	};

	testFailure(test::InjectFailure::ProtectMakeWritable, WriteFailure::ProtectMakeWritable, WriteIntent::Install, false, true);
	testFailure(test::InjectFailure::ProtectRestore, WriteFailure::ProtectRestore, WriteIntent::Install, true, false);
	testFailure(test::InjectFailure::ProtectVerifyMismatch, WriteFailure::ProtectVerify, WriteIntent::Install, true, false);
	testFailure(test::InjectFailure::FlushCache, WriteFailure::FlushCache, WriteIntent::Install, false, true);
	testFailure(test::InjectFailure::ProtectRestore, WriteFailure::ProtectRestore, WriteIntent::Rollback, true, false);

	WriteOutcome rollbackOk = WriteSpan(addr, kPatch, WriteIntent::Rollback, protSave, nullptr, "rollback_ok");
	bool         unrec = false;
	bool         instFail = false;
	ApplyOutcome(rollbackOk, WriteIntent::Rollback, unrec, instFail);
	Check(rollbackOk.ok, "rollback write ok");
	Check(ProtectionEquals(addr, protSave, nullptr, "prot after rollback"), "protect restored with modifiers");

	VirtualFree(mem, 0, MEM_RELEASE);

	if (g_failures == 0) {
		std::printf("papyrusvm_patch_memory_fault_test: PASS\n");
		return EXIT_SUCCESS;
	}
	std::printf("papyrusvm_patch_memory_fault_test: FAIL (%d)\n", g_failures);
	return EXIT_FAILURE;
}