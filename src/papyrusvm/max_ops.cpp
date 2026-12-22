// SE 1.5.97: 100=パッチなし。101–127=inline imm8。128+=27B cave（jb/jmp rel32 のみ。汎用レジスタ非破壊）。
#include "RE/Skyrim.h"

#include "hook_util.h"
#include "install.h"
#include "max_ops_codegen.h"
#include "patch_report.h"
#include "patch_util.h"
#include "settings.h"

#include "REL/Relocation.h"
#include "SKSE/Trampoline.h"

#include <array>
#include <cstring>

namespace skyshim::papyrusvm
{
	namespace
	{
		constexpr std::uint8_t kSeVanillaMaxOps[] = {
			0x41, 0xFF, 0xC6, 0x41, 0x83, 0xFE, 0x64, 0x41, 0xB8, 0x08, 0x2A, 0x00, 0x00, 0x0F, 0x82, 0x15, 0xFC, 0xFF, 0xFF
		};
		constexpr std::size_t kPatchSize = maxops_codegen::kInlinePatchSize;

		std::uintptr_t g_patchSite{ 0 };
		std::uintptr_t g_loopHead{ 0 };
		std::uintptr_t g_loopExit{ 0 };
		std::uint32_t  g_limit{ 0 };
		bool           g_willApply{ false };
		bool           g_useTrampoline{ false };

		std::array<std::uint8_t, patchutil::kMaxPatchSpan> g_preparedSite{};
		std::size_t                                        g_preparedSiteSize{ 0 };
		std::uintptr_t                                     g_cavePtr{ 0 };

		bool ConfigureSites()
		{
			const auto base = RELOCATION_ID(98520, 105176).address();
			g_patchSite = base + 0x498;
			g_loopHead = base + 0xC0;
			g_loopExit = base + 0x4AB;
			return g_patchSite && g_loopHead && g_loopExit;
		}
	}

	bool MaxOpsNeedsTrampoline()
	{
		return maxops_codegen::UsesTrampoline(maxops_codegen::EffectiveLimit(Settings::Get().maxOpsPerFrame));
	}

	bool RunMaxOps(LogFn a_log, PatchPhase a_phase)
	{
		const std::uint32_t iniLimit = Settings::Get().maxOpsPerFrame;
		g_limit = maxops_codegen::EffectiveLimit(iniLimit);
		if (iniLimit != g_limit && a_log) {
			a_log("PAPYRUS_VM max_ops=clamp (ini %u -> applied %u)", iniLimit, g_limit);
		}
		Settings::Get().maxOpsPerFrame = g_limit;

		if (!maxops_codegen::ShouldApplyPatch(g_limit)) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				if (g_limit == 0) {
					RecordPatch("max_ops", PatchOutcome::Disabled, "limit 0");
				} else {
					RecordPatch("max_ops", PatchOutcome::Disabled, "limit 100 vanilla equivalent (no patch)");
				}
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
			g_useTrampoline = maxops_codegen::UsesTrampoline(g_limit);
			if (g_useTrampoline) {
				const std::uintptr_t probeCave = g_patchSite + 0x10000;
				std::uint8_t         probe[maxops_codegen::kCaveSize]{};
				const auto built = maxops_codegen::BuildCave(probeCave, g_limit, g_loopHead, g_loopExit, probe, sizeof(probe));
				if (built.status != maxops_codegen::BuildStatus::Ok) {
					g_willApply = false;
					RecordPatch("max_ops", PatchOutcome::Failed, "rel32 preflight");
					if (a_log) a_log("PAPYRUS_VM max_ops=validate FAIL (cave preflight status=%d)", static_cast<int>(built.status));
					return false;
				}
			}
			g_willApply = true;
			return true;
		}

		if (a_phase == PatchPhase::Prepare) {
			if (!g_willApply) return true;
			patchutil::ReserveRollback(1);

			if (!g_useTrampoline) {
				const auto built = maxops_codegen::BuildInlineImm8(g_limit, kSeVanillaMaxOps, g_preparedSite.data(), g_preparedSite.size());
				if (built.status != maxops_codegen::BuildStatus::Ok) {
					RecordPatch("max_ops", PatchOutcome::Failed, "inline codegen");
					return false;
				}
				g_preparedSiteSize = built.size;
				return true;
			}

			auto& tramp = Trampoline();
			g_cavePtr = reinterpret_cast<std::uintptr_t>(tramp.allocate(maxops_codegen::kCaveSize));
			if (!g_cavePtr) {
				RecordPatch("max_ops", PatchOutcome::Failed, "trampoline alloc (prepare)");
				return false;
			}

			std::uint8_t cave[maxops_codegen::kCaveSize]{};
			const auto   built = maxops_codegen::BuildCave(g_cavePtr, g_limit, g_loopHead, g_loopExit, cave, sizeof(cave));
			if (built.status != maxops_codegen::BuildStatus::Ok || built.size != maxops_codegen::kCaveSize) {
				RecordPatch("max_ops", PatchOutcome::Failed, "cave codegen");
				return false;
			}
			if (!maxops_codegen::VerifyCaveRel32(cave, built.size, g_cavePtr, g_loopHead, g_loopExit)) {
				RecordPatch("max_ops", PatchOutcome::Failed, "cave rel32 verify");
				return false;
			}
			if (!patchutil::WriteTrampolineBytes(a_log, "max_ops.cave", g_cavePtr, std::span<const std::uint8_t>{ cave, built.size })) {
				RecordPatch("max_ops", PatchOutcome::Failed, "cave write");
				return false;
			}

			const auto siteBuilt =
				maxops_codegen::BuildPatchSiteJmp(g_patchSite, g_cavePtr, static_cast<std::uint8_t>(kPatchSize), g_preparedSite.data(), g_preparedSite.size());
			if (siteBuilt.status != maxops_codegen::BuildStatus::Ok) {
				RecordPatch("max_ops", PatchOutcome::Failed, "site branch codegen");
				return false;
			}
			g_preparedSiteSize = siteBuilt.size;
			if (!maxops_codegen::VerifyPatchSiteJmp(g_preparedSite.data(), g_preparedSiteSize, g_patchSite, g_cavePtr)) {
				RecordPatch("max_ops", PatchOutcome::Failed, "site branch verify");
				return false;
			}
			return true;
		}

		if (a_phase == PatchPhase::Apply) {
			if (!g_willApply || g_preparedSiteSize == 0) return true;

			if (!patchutil::RevalidateVanillaBeforeWrite(a_log, "max_ops", g_patchSite, vanillaSpan)) {
				RecordPatch("max_ops", PatchOutcome::Failed, "vanilla re-check before write");
				return false;
			}

			const auto saved = patchutil::Save(g_patchSite, g_preparedSiteSize);
			if (!saved.ValidForRollback() || saved.size != g_preparedSiteSize) {
				RecordPatch("max_ops", PatchOutcome::Failed, "save original bytes or page protect");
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

			if (g_useTrampoline && g_cavePtr) {
				std::uint8_t expectedCave[maxops_codegen::kCaveSize]{};
				const auto   built = maxops_codegen::BuildCave(g_cavePtr, g_limit, g_loopHead, g_loopExit, expectedCave, sizeof(expectedCave));
				if (built.status != maxops_codegen::BuildStatus::Ok ||
					!patchutil::BytesMatch(g_cavePtr, std::span<const std::uint8_t>{ expectedCave, built.size }) ||
					!maxops_codegen::VerifyCaveRel32(expectedCave, built.size, g_cavePtr, g_loopHead, g_loopExit)) {
					if (a_log) a_log("PAPYRUS_VM max_ops=verify FAIL (cave readback)");
					RecordPatch("max_ops", PatchOutcome::Failed, "verify cave readback");
					return false;
				}
			}

			RecordPatch("max_ops", PatchOutcome::Applied, g_useTrampoline ? "cave27+rel32" : "inline imm8");
			if (a_log) {
				a_log("PAPYRUS_VM max_ops applied limit=%u site=%p mode=%s", g_limit, reinterpret_cast<void*>(g_patchSite),
					g_useTrampoline ? "cave27 jb+jmp rel32" : "inline cmp imm8");
			}
			return true;
		}

		return true;
	}
}