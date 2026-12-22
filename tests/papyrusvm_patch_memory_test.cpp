#include "papyrusvm/patch_memory_win.h"

#include <Windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>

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

	const std::uint8_t kPatch[] = { 0x90, 0x90, 0x90, 0x90, 0x90 };
	void*              mem = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	Check(mem != nullptr, "VirtualAlloc");

	const auto addr = reinterpret_cast<std::uintptr_t>(mem);
	Check(SpanFitsSinglePage(addr, sizeof(kPatch)), "single page span");
	Check(!SpanFitsSinglePage(addr, 4097), "reject cross-page size");

	std::uint32_t protBefore{};
	Check(CapturePageProtection(addr, &protBefore), "query prot before");

	const auto writeOk = WriteSpan(addr, kPatch, WriteIntent::Install, 0, nullptr, "test_write");
	Check(writeOk.ok, "write ok");
	Check(ProtectionEquals(addr, protBefore, nullptr, "test_after_write"), "prot restored");

	const std::uint8_t kOrig[] = { 0x41, 0xFF, 0xC6, 0x41, 0x83 };
	std::memcpy(mem, kOrig, sizeof(kOrig));
	Check(CapturePageProtection(addr, &protBefore), "prot before rollback");
	Check(WriteSpan(addr, kPatch, WriteIntent::Rollback, protBefore, nullptr, "restore").ok, "restore bytes+prot");
	Check(std::memcmp(mem, kPatch, sizeof(kPatch)) == 0, "bytes written");

	Check(WriteSpan(addr, std::span<const std::uint8_t>{ kOrig, sizeof(kOrig) }, WriteIntent::Rollback, protBefore, nullptr, "rollback").ok,
		"rollback original");
	Check(std::memcmp(mem, kOrig, sizeof(kOrig)) == 0, "restored match");

	Check(!WriteSpan(0, kPatch, WriteIntent::Install, 0, nullptr, "bad_addr").ok, "reject null address");
	Check(!WriteSpan(addr, kPatch, WriteIntent::Rollback, 0, nullptr, "rollback_no_protect").ok, "rollback rejects protect 0");

	std::memcpy(mem, kOrig, sizeof(kOrig));
	test::SetInjectFailure(test::InjectFailure::CaptureProtect);
	const auto blocked = WriteSpan(addr, kPatch, WriteIntent::Install, 0, nullptr, "capture_fail");
	test::ClearInjectFailure();
	Check(!blocked.ok, "capture protect fail");
	Check(std::memcmp(mem, kOrig, sizeof(kOrig)) == 0, "bytes unchanged on capture fail");

	VirtualFree(mem, 0, MEM_RELEASE);

	if (g_failures == 0) {
		std::printf("papyrusvm_patch_memory_test: PASS\n");
		return EXIT_SUCCESS;
	}
	std::printf("papyrusvm_patch_memory_test: FAIL (%d)\n", g_failures);
	return EXIT_FAILURE;
}