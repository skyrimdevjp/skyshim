// 1.5.97: SkyrimSE.exe の RV A + オフセットで採取した vanilla 命令列と照合してからパッチ。
#include "hook_util.h"
#include "install.h"
#include "patch_report.h"
#include "patch_util.h"
#include "settings.h"

#include "REL/Relocation.h"
#include "RE/Skyrim.h"
#include "SKSE/Trampoline.h"

#include <algorithm>
#include <xbyak/xbyak.h>

namespace skyshim::papyrusvm
{
	namespace
	{
		// SE 1.5.97 @ id 98520 + 0x498 (19 bytes)
		constexpr std::uint8_t kSeVanillaMaxOps[] = {
			0x41, 0xFF, 0xC6, 0x41, 0x83, 0xFE, 0x64, 0x41, 0xB8, 0x08, 0x2A, 0x00, 0x00, 0x0F, 0x82, 0x15, 0xFC, 0xFF, 0xFF
		};

		std::uintptr_t g_patchSite{ 0 };
		std::uintptr_t g_loopHead{ 0 };
		std::uintptr_t g_loopExit{ 0 };
		int            g_nopSpan{ 0 };
		std::uint32_t  g_limit{ 0 };
		bool           g_willApply{ false };

		bool ConfigureSites()
		{
			const auto base = RELOCATION_ID(98520, 105176).address();
#if defined(SKYRIM_SUPPORT_AE)
			if (REL::Module::IsAE()) {
				g_patchSite = base + 0xAB1;
				g_loopHead = base + 0xB0;
				g_loopExit = base + 0xABE;
				g_nopSpan = 0xD;
				return true;
			}
#endif
			g_patchSite = base + 0x498;
			g_loopHead = base + 0xC0;
			g_loopExit = base + 0x4AB;
			g_nopSpan = 0x13;
			return true;
		}

		struct OpsBudgetCave : Xbyak::CodeGenerator
		{
			OpsBudgetCave(std::uintptr_t a_loopHead, std::uintptr_t a_loopExit, std::uint32_t a_limit)
			{
#if defined(SKYRIM_SUPPORT_AE)
				inc(r15d);
				cmp(r15d, a_limit);
				jb("keep");
				mov(rcx, a_loopExit);
				jmp(rcx);
				L("keep");
				mov(rcx, a_loopHead);
				jmp(rcx);
#else
				inc(r14d);
				cmp(r14d, a_limit);
				mov(r8d, 10760);
				jb("keep");
				mov(rcx, a_loopExit);
				jmp(rcx);
				L("keep");
				mov(rcx, a_loopHead);
				jmp(rcx);
#endif
			}
		};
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

#if defined(SKYRIM_SUPPORT_AE)
		if (REL::Module::IsAE()) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("max_ops", PatchOutcome::Failed, "AE byte signature not verified yet");
			}
			return false;
		}
#endif

		if (a_phase == PatchPhase::Validate) {
			const auto expected = std::span<const std::uint8_t>{ kSeVanillaMaxOps, sizeof(kSeVanillaMaxOps) };
			if (!patchutil::ValidateVanillaOrAbort(a_log, "max_ops", g_patchSite, expected)) {
				g_willApply = false;
				RecordPatch("max_ops", PatchOutcome::Failed, "vanilla signature");
				return false;
			}
			g_willApply = true;
			return true;
		}

		if (!g_willApply) return true;

		OpsBudgetCave cave(g_loopHead, g_loopExit, g_limit);
		auto&            tramp = Trampoline();
		patchutil::PushRollback(patchutil::Save(g_patchSite, static_cast<std::size_t>(g_nopSpan)));

		REL::safe_fill(g_patchSite, REL::NOP, static_cast<std::size_t>(g_nopSpan));
		const auto cavePtr = tramp.allocate(cave);
		if (!cavePtr) {
			patchutil::RollbackAll(a_log);
			RecordPatch("max_ops", PatchOutcome::Failed, "trampoline alloc");
			return false;
		}
		tramp.write_branch<5>(g_patchSite, cavePtr);
		RecordPatch("max_ops", PatchOutcome::Applied, nullptr);
		if (a_log) {
			a_log("PAPYRUS_VM max_ops applied limit=%u site=%p", g_limit, reinterpret_cast<void*>(g_patchSite));
		}
		return true;
	}
}