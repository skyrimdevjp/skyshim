// C++ コード生成の単体試験（ゲーム/CommonLib 非依存）。
#include "papyrusvm/max_ops_codegen.h"
#include "papyrusvm/stack_dump_codegen.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{
	int g_failures = 0;

	void Check(bool a_cond, const char* a_msg)
	{
		if (!a_cond) {
			std::fprintf(stderr, "FAIL: %s\n", a_msg);
			++g_failures;
		}
	}

	const std::uint8_t kVanilla19[] = {
		0x41, 0xFF, 0xC6, 0x41, 0x83, 0xFE, 0x64, 0x41, 0xB8, 0x08, 0x2A, 0x00, 0x00, 0x0F, 0x82, 0x15, 0xFC, 0xFF, 0xFF
	};

	void TestMaxOpsEffective()
	{
		using namespace skyshim::papyrusvm::maxops_codegen;
		Check(EffectiveLimit(0) == 0, "effective 0");
		Check(EffectiveLimit(1) == 100, "effective 1 -> 100");
		Check(EffectiveLimit(99) == 100, "effective 99 -> 100");
		Check(EffectiveLimit(100) == 100, "effective 100");
		Check(EffectiveLimit(101) == 101, "effective 101");
		Check(EffectiveLimit(127) == 127, "effective 127");
		Check(EffectiveLimit(128) == 128, "effective 128");
		Check(EffectiveLimit(500) == 500, "effective 500");
		Check(EffectiveLimit(2000) == 2000, "effective 2000");
		Check(EffectiveLimit(2001) == 2000, "effective 2001 clamp");

		Check(!ShouldApplyPatch(0), "no patch 0");
		Check(!ShouldApplyPatch(100), "no patch 100");
		Check(ShouldApplyPatch(101), "patch 101");
		Check(!UsesTrampoline(127), "no tramp 127");
		Check(UsesTrampoline(128), "tramp 128");
	}

	void TestMaxOpsInline()
	{
		using namespace skyshim::papyrusvm::maxops_codegen;
		std::uint8_t out[kInlinePatchSize]{};
		const auto   r = BuildInlineImm8(127, kVanilla19, out, sizeof(out));
		Check(r.status == BuildStatus::Ok && r.size == kInlinePatchSize, "inline 127 ok");
		Check(out[6] == 127, "inline imm8 byte");
		Check(out[0] == 0x41 && out[2] == 0xC6, "inc r14d prefix");

		const auto bad = BuildInlineImm8(128, kVanilla19, out, sizeof(out));
		Check(bad.status == BuildStatus::BadLimit, "inline rejects 128");
	}

	void TestMaxOpsCave27()
	{
		using namespace skyshim::papyrusvm::maxops_codegen;
		const std::uintptr_t base = 0x00007FF612780000ULL;
		const std::uintptr_t patchSite = base + 0x498;
		const std::uintptr_t loopHead = base + 0xC0;
		const std::uintptr_t loopExit = base + 0x4AB;
		const std::uintptr_t caveAddr = patchSite + 0x8000;

		std::uint8_t cave[kCaveSize]{};
		for (std::uint32_t limit : { 128U, 200U, 500U, 1000U, 2000U }) {
			const auto built = BuildCave(caveAddr, limit, loopHead, loopExit, cave, sizeof(cave));
			Check(built.status == BuildStatus::Ok && built.size == kCaveSize, "cave size 27");
			Check(VerifyCaveRel32(cave, built.size, caveAddr, loopHead, loopExit), "cave rel32 decode");
			Check(cave[0] == 0x41 && cave[2] == 0xC6, "cave inc r14d");
			Check(cave[22] == 0xE9, "cave ends with jmp rel32");
			bool hasMovRax = false;
			for (std::size_t i = 0; i + 1 < built.size; ++i) {
				if (cave[i] == 0x48 && cave[i + 1] == 0xB8) hasMovRax = true;
			}
			Check(!hasMovRax, "cave has no mov rax (no scratch reg)");
		}

		std::uint8_t small[26]{};
		Check(BuildCave(caveAddr, 500, loopHead, loopExit, small, sizeof(small)).status == BuildStatus::BufferTooSmall, "capacity reject");

		Check(BuildCave(caveAddr, 101, loopHead, loopExit, cave, sizeof(cave)).status == BuildStatus::BadLimit, "cave rejects 101");
	}

	void TestMaxOpsRel32Range()
	{
		using namespace skyshim::papyrusvm::maxops_codegen;
		std::int32_t rel{};
		Check(TryEncodeRel32(0, 0x80000000ULL, &rel) == BuildStatus::Rel32OutOfRange, "rel32 max overflow");
		Check(TryEncodeRel32(0x100000005ULL, 0, &rel) == BuildStatus::Rel32OutOfRange, "rel32 min overflow");

		Check(TryEncodeRel32(0x2000, 0x1000, &rel) == BuildStatus::Ok && rel == -0x1000, "rel32 negative");
		Check(TryEncodeRel32(0x1000, 0x3000, &rel) == BuildStatus::Ok && rel == 0x2000, "rel32 positive");

		const std::uintptr_t farTarget = 0xFFFF000000000000ULL;
		Check(TryEncodeRel32(0x1000, farTarget, &rel) == BuildStatus::Rel32OutOfRange, "rel32 far reject");

		Check(TryEncodeRel32(0, 0x7FFFFFFFULL, &rel) == BuildStatus::Ok && rel == 0x7FFFFFFF, "rel32 INT32_MAX");
		Check(TryEncodeRel32(0, 0x80000000ULL, &rel) == BuildStatus::Rel32OutOfRange, "just past INT32_MAX");
		Check(TryEncodeRel32(0x80000000ULL, 0, &rel) == BuildStatus::Ok && rel == static_cast<std::int32_t>(0x80000000U), "rel32 INT32_MIN");
		Check(TryEncodeRel32(0x80000001ULL, 0, &rel) == BuildStatus::Rel32OutOfRange, "just past INT32_MIN");
		Check(TryEncodeRel32(0, 0, nullptr) != BuildStatus::Ok, "null rel out rejected");
	}

	void TestMaxOpsCaveBytesFull()
	{
		using namespace skyshim::papyrusvm::maxops_codegen;
		const std::uintptr_t caveAddr = 0x00007FF612788000ULL;
		const std::uintptr_t loopHead = 0x00007FF6127800C0ULL;
		const std::uintptr_t loopExit = 0x00007FF6127804ABULL;
		std::uint8_t         cave[kCaveSize]{};
		const auto           built = BuildCave(caveAddr, 500, loopHead, loopExit, cave, sizeof(cave));
		Check(built.status == BuildStatus::Ok, "cave 500 built");
		const std::uint8_t expectPrefix[] = { 0x41, 0xFF, 0xC6, 0x41, 0x81, 0xFE };
		Check(std::memcmp(cave, expectPrefix, sizeof(expectPrefix)) == 0, "inc+cmp prefix");
		std::uint32_t imm{};
		std::memcpy(&imm, cave + 6, 4);
		Check(imm == 500U, "cmp imm32 limit");
		Check(cave[10] == 0x41 && cave[11] == 0xB8 && cave[12] == 0x08 && cave[13] == 0x2A, "mov r8d 10760");
		Check(cave[16] == 0x0F && cave[17] == 0x82, "jb opcode");
		Check(cave[22] == 0xE9, "jmp rel32 opcode");
		Check(VerifyCaveRel32(cave, kCaveSize, caveAddr, loopHead, loopExit), "branch targets exact");
		Check(BuildCave(caveAddr, 500, loopHead, loopExit, nullptr, kCaveSize).status == BuildStatus::BufferTooSmall, "null out rejected");
	}

	void TestMaxOpsInlineUnchanged()
	{
		using namespace skyshim::papyrusvm::maxops_codegen;
		std::uint8_t out[kInlinePatchSize]{};
		const auto   r = BuildInlineImm8(101, kVanilla19, out, sizeof(out));
		Check(r.status == BuildStatus::Ok, "inline 101");
		for (std::size_t i = 0; i < kInlinePatchSize; ++i) {
			if (i == 6) continue;
			if (out[i] != kVanilla19[i]) {
				Check(false, "inline byte unchanged");
				break;
			}
		}
		Check(out[6] == 101, "inline imm8 only changes limit");
	}

	void TestStackDumpImm32Bytes()
	{
		using namespace skyshim::papyrusvm::stackdump_codegen;
		const auto b15000 = MakeAddEaxImm32(15000);
		Check(b15000[0] == 0x05 && b15000[1] == 0x98 && b15000[2] == 0x3A && b15000[3] == 0x00 && b15000[4] == 0x00, "15000 imm le");
		const auto b128 = MakeAddEaxImm32(128);
		Check(b128[1] == 0x80 && b128[2] == 0x00, "128 imm le");
	}

	void TestMaxOpsPatchSiteJmp()
	{
		using namespace skyshim::papyrusvm::maxops_codegen;
		const std::uintptr_t patchSite = 0x00007FF612780498ULL;
		const std::uintptr_t caveAddr = patchSite + 0x5000;
		std::uint8_t         site[19]{};
		const auto           built = BuildPatchSiteJmp(patchSite, caveAddr, 19, site, sizeof(site));
		Check(built.status == BuildStatus::Ok, "site jmp built");
		Check(VerifyPatchSiteJmp(site, built.size, patchSite, caveAddr), "site jmp verify");
		Check(BuildPatchSiteJmp(patchSite, caveAddr, 19, nullptr, 19).status == BuildStatus::BufferTooSmall, "site jmp null out");
	}

	void TestMaxOpsCave500Golden()
	{
		using namespace skyshim::papyrusvm::maxops_codegen;
		const std::uintptr_t caveAddr = 0x00007FF612788000ULL;
		const std::uintptr_t loopHead = 0x00007FF6127800C0ULL;
		const std::uintptr_t loopExit = 0x00007FF6127804ABULL;
		std::uint8_t         cave[kCaveSize]{};
		const auto           built = BuildCave(caveAddr, 500, loopHead, loopExit, cave, sizeof(cave));
		Check(built.status == BuildStatus::Ok && built.size == kCaveSize, "cave 500 size");
		const std::uint8_t golden[] = {
			0x41, 0xFF, 0xC6, 0x41, 0x81, 0xFE, 0xF4, 0x01, 0x00, 0x00, 0x41, 0xB8, 0x08, 0x2A, 0x00, 0x00,
			0x0F, 0x82, 0xAA, 0x80, 0xFF, 0xFF, 0xE9, 0x90, 0x84, 0xFF, 0xFF
		};
		Check(std::memcmp(cave, golden, sizeof(golden)) == 0, "cave 500 full byte golden");
		Check(VerifyCaveRel32(cave, kCaveSize, caveAddr, loopHead, loopExit), "cave 500 branch targets");
	}

	void TestStackDump()
	{
		using namespace skyshim::papyrusvm::stackdump_codegen;
		Check(EffectiveTimeoutMs(-1) == -1, "timeout -1");
		Check(EffectiveTimeoutMs(0) == 0, "timeout 0");
		Check(!ShouldApplyPatch(-1), "no patch -1");
		Check(!ShouldApplyPatch(0), "no patch 0");
		Check(!ShouldApplyPatch(5000), "no patch 5000 vanilla");
		Check(ShouldApplyPatch(15000), "patch 15000");

		for (int ms : { 1, 127, 128, 5000, 15000, 50'000'000 }) {
			const int eff = EffectiveTimeoutMs(ms);
			if (ms == 5000) {
				Check(!ShouldApplyPatch(eff), "5000 stays vanilla");
			}
			if (ShouldApplyPatch(eff)) {
				const auto bytes = MakeAddEaxImm32(static_cast<std::uint32_t>(eff));
				Check(bytes.size() == kPatchSize && bytes[0] == 0x05, "add eax opcode");
			}
		}
		Check(EffectiveTimeoutMs(60'000'000) == 50'000'000, "timeout clamp");
	}
}

int main()
{
	TestMaxOpsEffective();
	TestMaxOpsInline();
	TestMaxOpsCave27();
	TestMaxOpsCaveBytesFull();
	TestMaxOpsInlineUnchanged();
	TestMaxOpsRel32Range();
	TestMaxOpsPatchSiteJmp();
	TestMaxOpsCave500Golden();
	TestStackDump();
	TestStackDumpImm32Bytes();

	if (g_failures == 0) {
		std::printf("papyrusvm_codegen_test: PASS (all cases)\n");
		return EXIT_SUCCESS;
	}
	std::printf("papyrusvm_codegen_test: FAIL (%d cases)\n", g_failures);
	return EXIT_FAILURE;
}