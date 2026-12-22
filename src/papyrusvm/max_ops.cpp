// SE 1.5.97: vanilla 命令列照合。カウンタは r14d。上限100はパッチせずバニラ等価。101–127は imm8 のみ変更。128+ はトランポリン（jb rel32 + rax 経由 jmp；r11/rcx 非破壊）。
#include "RE/Skyrim.h"

#include "hook_util.h"
#include "install.h"
#include "patch_report.h"
#include "patch_util.h"
#include "settings.h"

#include "REL/Relocation.h"
#include "SKSE/Trampoline.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>

namespace skyshim::papyrusvm
{
	namespace
	{
		constexpr std::uint8_t kSeVanillaMaxOps[] = {
			0x41, 0xFF, 0xC6, 0x41, 0x83, 0xFE, 0x64, 0x41, 0xB8, 0x08, 0x2A, 0x00, 0x00, 0x0F, 0x82, 0x15, 0xFC, 0xFF, 0xFF
		};
		constexpr std::size_t kPatchSize = sizeof(kSeVanillaMaxOps);
		constexpr int         kVanillaLimit = 100;

		std::uintptr_t g_patchSite{ 0 };
		std::uintptr_t g_loopHead{ 0 };
		std::uintptr_t g_loopExit{ 0 };
		std::uint32_t  g_limit{ 0 };
		bool           g_willApply{ false };
		bool           g_useTrampoline{ false };

		std::array<std::uint8_t, patchutil::kMaxPatchSpan> g_preparedSite{};
		std::size_t                                        g_preparedSiteSize{ 0 };
		std::uintptr_t                                     g_cavePtr{ 0 };
		std::size_t                                        g_caveSize{ 0 };

		bool ConfigureSites()
		{
			const auto base = RELOCATION_ID(98520, 105176).address();
			g_patchSite = base + 0x498;
			g_loopHead = base + 0xC0;
			g_loopExit = base + 0x4AB;
			return g_patchSite && g_loopHead && g_loopExit;
		}

		std::size_t BuildCaveBytes(std::uintptr_t a_caveAddr, std::uint32_t a_limit, std::uint8_t* a_out, std::size_t a_cap)
		{
			std::size_t off = 0;
			auto        emit = [&](const void* a_p, std::size_t a_n) {
                if (off + a_n > a_cap) return false;
                std::memcpy(a_out + off, a_p, a_n);
                off += a_n;
                return true;
            };

			const std::uint8_t incR14[] = { 0x41, 0xFF, 0xC6 };
			if (!emit(incR14, sizeof(incR14))) return 0;

			const std::uint8_t cmpHdr[] = { 0x41, 0x81, 0xFE };
			if (!emit(cmpHdr, sizeof(cmpHdr))) return 0;
			if (!emit(&a_limit, sizeof(a_limit))) return 0;

			const std::uint8_t movR8[] = { 0x41, 0xB8, 0x08, 0x2A, 0x00, 0x00 };
			if (!emit(movR8, sizeof(movR8))) return 0;

			const std::uint8_t jbHdr[] = { 0x0F, 0x82 };
			if (!emit(jbHdr, sizeof(jbHdr))) return 0;
			const std::uintptr_t jbFrom = a_caveAddr + off + 4;
			const auto           jbRel = static_cast<std::int32_t>(g_loopHead - jbFrom);
			if (!emit(&jbRel, sizeof(jbRel))) return 0;

			const std::uint8_t movRaxHdr[] = { 0x48, 0xB8 };
			if (!emit(movRaxHdr, sizeof(movRaxHdr))) return 0;
			const std::uintptr_t exit = g_loopExit;
			if (!emit(&exit, sizeof(exit))) return 0;

			const std::uint8_t jmpRax[] = { 0xFF, 0xE0 };
			if (!emit(jmpRax, sizeof(jmpRax))) return 0;

			return off;
		}

		void BuildExpectedSiteWithBranch(std::uintptr_t a_cavePtr)
		{
			g_preparedSiteSize = kPatchSize;
			g_preparedSite.fill(REL::NOP);
			g_preparedSite[0] = 0xE9;
			const auto rel = static_cast<std::int32_t>(a_cavePtr - (g_patchSite + 5));
			std::memcpy(&g_preparedSite[1], &rel, sizeof(rel));
		}

		bool BuildInlineExpected(std::uint32_t a_limit)
		{
			g_preparedSiteSize = kPatchSize;
			std::memcpy(g_preparedSite.data(), kSeVanillaMaxOps, kPatchSize);
			g_preparedSite[6] = static_cast<std::uint8_t>(a_limit);
			return true;
		}
	}

	bool RunMaxOps(LogFn a_log, PatchPhase a_phase)
	{
		g_limit = Settings::Get().maxOpsPerFrame;
		if (g_limit == 0) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("max_ops", PatchOutcome::Disabled, "limit 0");
			}
			return true;
		}
		if (g_limit < static_cast<std::uint32_t>(kVanillaLimit) || g_limit > 2000) {
			if (a_log) a_log("PAPYRUS_VM max_ops=clamp (ini %u; allowed 100-2000 or 0)", g_limit);
			g_limit = static_cast<std::uint32_t>(std::clamp<long>(static_cast<long>(g_limit), kVanillaLimit, 2000L));
		}

		if (g_limit == static_cast<std::uint32_t>(kVanillaLimit)) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("max_ops", PatchOutcome::Disabled, "limit 100 vanilla equivalent (no patch)");
			}
			return true;
		}

		if (!ConfigureSites()) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("max_ops", PatchOutcome::Failed, "site resolution");
			}
			return false;
		}

		const auto vanillaSpan = std::span<const std::uint8_t>{ kSeVanillaMaxOps, kPatchSize };

		if (a_phase == PatchPhase::Validate) {
			if (!patchutil::ValidateVanillaOrAbort(a_log, "max_ops", g_patchSite, vanillaSpan)) {
				g_willApply = false;
				RecordPatch("max_ops", PatchOutcome::Failed, "vanilla signature");
				return false;
			}
			if (!patchutil::ValidateBranchTarget(g_loopHead, a_log, "max_ops.loopHead") ||
				!patchutil::ValidateBranchTarget(g_loopExit, a_log, "max_ops.loopExit")) {
				g_willApply = false;
				RecordPatch("max_ops", PatchOutcome::Failed, "branch targets");
				return false;
			}
			g_useTrampoline = g_limit > 127;
			g_willApply = true;
			return true;
		}

		if (a_phase == PatchPhase::Prepare) {
			if (!g_willApply) return true;
			if (!g_useTrampoline) {
				if (!BuildInlineExpected(g_limit)) {
					RecordPatch("max_ops", PatchOutcome::Failed, "inline expected bytes");
					return false;
				}
				return true;
			}

			std::uint8_t      sizeProbe[patchutil::kMaxPatchSpan]{};
			const std::size_t caveLen = BuildCaveBytes(0, g_limit, sizeProbe, sizeof(sizeProbe));
			if (caveLen == 0 || caveLen > patchutil::kMaxPatchSpan) {
				RecordPatch("max_ops", PatchOutcome::Failed, "cave codegen size");
				return false;
			}
			g_caveSize = caveLen;

			auto& tramp = Trampoline();
			g_cavePtr = reinterpret_cast<std::uintptr_t>(tramp.allocate(caveLen));
			if (!g_cavePtr) {
				RecordPatch("max_ops", PatchOutcome::Failed, "trampoline alloc (prepare)");
				return false;
			}

			std::uint8_t finalCave[patchutil::kMaxPatchSpan]{};
			const std::size_t finalLen = BuildCaveBytes(g_cavePtr, g_limit, finalCave, sizeof(finalCave));
			if (finalLen != caveLen) {
				RecordPatch("max_ops", PatchOutcome::Failed, "cave rel32 fixup");
				return false;
			}
			if (!patchutil::WriteTrampolineBytes(a_log, "max_ops.cave", g_cavePtr, std::span<const std::uint8_t>{ finalCave, finalLen })) {
				RecordPatch("max_ops", PatchOutcome::Failed, "cave write");
				return false;
			}
			BuildExpectedSiteWithBranch(g_cavePtr);
			return true;
		}

		if (a_phase == PatchPhase::Apply) {
			if (!g_willApply || g_preparedSiteSize == 0) return true;

			if (!patchutil::RevalidateVanillaBeforeWrite(a_log, "max_ops", g_patchSite, vanillaSpan)) {
				RecordPatch("max_ops", PatchOutcome::Failed, "vanilla re-check before write");
				return false;
			}

			const auto saved = patchutil::Save(g_patchSite, g_preparedSiteSize);
			if (!saved.address || saved.size != g_preparedSiteSize) {
				RecordPatch("max_ops", PatchOutcome::Failed, "save original bytes");
				return false;
			}
			patchutil::PushRollback(saved);

			const auto writeSpan = std::span<const std::uint8_t>{ g_preparedSite.data(), g_preparedSiteSize };
			if (!patchutil::WriteBytes(a_log, "max_ops", g_patchSite, writeSpan)) {
				RecordPatch("max_ops", PatchOutcome::Failed, "write");
				return false;
			}
			return true;
		}

		if (a_phase == PatchPhase::Verify) {
			if (!g_willApply || g_preparedSiteSize == 0) return true;

			const auto expected = std::span<const std::uint8_t>{ g_preparedSite.data(), g_preparedSiteSize };
			if (!patchutil::BytesMatch(g_patchSite, expected)) {
				if (a_log) a_log("PAPYRUS_VM max_ops=verify FAIL (site readback mismatch %p)", reinterpret_cast<void*>(g_patchSite));
				RecordPatch("max_ops", PatchOutcome::Failed, "verify site readback");
				return false;
			}

			if (g_useTrampoline && g_cavePtr && g_caveSize) {
				std::uint8_t expectedCave[patchutil::kMaxPatchSpan]{};
				const std::size_t n = BuildCaveBytes(g_cavePtr, g_limit, expectedCave, sizeof(expectedCave));
				if (n == 0 || !patchutil::BytesMatch(g_cavePtr, std::span<const std::uint8_t>{ expectedCave, n })) {
					if (a_log) a_log("PAPYRUS_VM max_ops=verify FAIL (cave readback)");
					RecordPatch("max_ops", PatchOutcome::Failed, "verify cave readback");
					return false;
				}
			}

			RecordPatch("max_ops", PatchOutcome::Applied, g_useTrampoline ? "trampoline" : "inline imm8");
			if (a_log) {
				a_log("PAPYRUS_VM max_ops applied limit=%u site=%p mode=%s", g_limit, reinterpret_cast<void*>(g_patchSite),
					g_useTrampoline ? "cave+jb+rax" : "inline cmp imm8");
			}
			return true;
		}

		return true;
	}
}