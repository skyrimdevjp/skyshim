// SE 1.5.97: vanilla 命令列照合。カウンタは r14d（inc/cmp/jb）。exit/loop へは r11 経由（rcx 非破壊）。
#include "hook_util.h"
#include "install.h"
#include "patch_report.h"
#include "patch_util.h"
#include "settings.h"

#include "REL/Relocation.h"
#include "RE/Skyrim.h"
#include "SKSE/Trampoline.h"

#include <algorithm>
#include <memory>
#include <xbyak/xbyak.h>

namespace skyshim::papyrusvm
{
	namespace
	{
		constexpr std::uint8_t kSeVanillaMaxOps[] = {
			0x41, 0xFF, 0xC6, 0x41, 0x83, 0xFE, 0x64, 0x41, 0xB8, 0x08, 0x2A, 0x00, 0x00, 0x0F, 0x82, 0x15, 0xFC, 0xFF, 0xFF
		};

		std::uintptr_t g_patchSite{ 0 };
		std::uintptr_t g_loopHead{ 0 };
		std::uintptr_t g_loopExit{ 0 };
		int            g_nopSpan{ 0 };
		std::uint32_t  g_limit{ 0 };
		bool           g_willApply{ false };

		struct OpsBudgetCave : Xbyak::CodeGenerator
		{
			OpsBudgetCave(std::uintptr_t a_loopHead, std::uintptr_t a_loopExit, std::uint32_t a_limit)
			{
				inc(r14d);
				cmp(r14d, a_limit);
				mov(r8d, 10760);
				jb("keep");
				mov(r11, a_loopExit);
				jmp(r11);
				L("keep");
				mov(r11, a_loopHead);
				jmp(r11);
			}
		};

		bool ConfigureSites()
		{
			const auto base = RELOCATION_ID(98520, 105176).address();
			g_patchSite = base + 0x498;
			g_loopHead = base + 0xC0;
			g_loopExit = base + 0x4AB;
			g_nopSpan = 0x13;
			return g_patchSite && g_loopHead && g_loopExit;
		}

		std::unique_ptr<OpsBudgetCave> g_preparedCave;

		bool PrepareCave(LogFn a_log)
		{
			try {
				g_preparedCave = std::make_unique<OpsBudgetCave>(g_loopHead, g_loopExit, g_limit);
			} catch (...) {
				if (a_log) a_log("PAPYRUS_VM max_ops=validate FAIL (codegen exception)");
				return false;
			}
			return g_preparedCave && g_preparedCave->getSize() > 0;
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
		if (g_limit < 100 || g_limit > 2000) {
			if (a_log) a_log("PAPYRUS_VM max_ops=clamp (ini %u; allowed 100-2000 or 0)", g_limit);
			g_limit = static_cast<std::uint32_t>(std::clamp<long>(static_cast<long>(g_limit), 100L, 2000L));
		}

		if (!ConfigureSites()) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("max_ops", PatchOutcome::Failed, "site resolution");
			}
			return false;
		}

		if (a_phase == PatchPhase::Validate) {
			const auto expected = std::span<const std::uint8_t>{ kSeVanillaMaxOps, sizeof(kSeVanillaMaxOps) };
			if (!patchutil::ValidateVanillaOrAbort(a_log, "max_ops", g_patchSite, expected)) {
				g_willApply = false;
				RecordPatch("max_ops", PatchOutcome::Failed, "vanilla signature");
				return false;
			}
			if (!PrepareCave(a_log)) {
				g_willApply = false;
				RecordPatch("max_ops", PatchOutcome::Failed, "codegen prepare");
				return false;
			}
			g_willApply = true;
			return true;
		}

		if (!g_willApply || !g_preparedCave) return true;

		auto& tramp = Trampoline();
		patchutil::PushRollback(patchutil::Save(g_patchSite, static_cast<std::size_t>(g_nopSpan)));

		REL::safe_fill(g_patchSite, REL::NOP, static_cast<std::size_t>(g_nopSpan));
		const auto cavePtr = tramp.allocate(*g_preparedCave);
		if (!cavePtr) {
			RecordPatch("max_ops", PatchOutcome::Failed, "trampoline alloc");
			return false;
		}
		tramp.write_branch<5>(g_patchSite, cavePtr);
		if (!patchutil::BytesMatch(g_patchSite, std::span<const std::uint8_t>{ reinterpret_cast<const std::uint8_t*>(g_patchSite), 5 })) {
			// branch written: first byte should be E9
			const auto* p = reinterpret_cast<const std::uint8_t*>(g_patchSite);
			if (p[0] != 0xE9) {
				if (a_log) a_log("PAPYRUS_VM max_ops=FAIL (branch write verify)");
				return false;
			}
		}
		RecordPatch("max_ops", PatchOutcome::Applied, nullptr);
		if (a_log) {
			a_log("PAPYRUS_VM max_ops applied limit=%u site=%p (r14d/frame; vanilla cmp was 100)", g_limit,
				reinterpret_cast<void*>(g_patchSite));
		}
		g_preparedCave.reset();
		return true;
	}
}