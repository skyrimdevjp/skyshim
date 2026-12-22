#include "RE/Skyrim.h"

#include "install.h"
#include "patch_report.h"
#include "patch_util.h"
#include "settings.h"
#include "stack_dump_codegen.h"

#include "REL/Relocation.h"

#include <array>

namespace skyshim::papyrusvm
{
	namespace
	{
		constexpr std::uint8_t kSeVanillaAdd[] = { 0x05, 0x88, 0x13, 0x00, 0x00 };
		constexpr std::size_t  kPatchSize = stackdump_codegen::kPatchSize;

		std::uintptr_t g_site{ 0 };
		int            g_effectiveMs{ 0 };
		bool           g_willApply{ false };
		std::array<std::uint8_t, kPatchSize> g_expected{};
	}

	bool RunStackDumpTimeout(LogFn a_log, PatchPhase a_phase)
	{
		const int iniMs = Settings::Get().stackDumpTimeoutMs;
		g_effectiveMs = stackdump_codegen::EffectiveTimeoutMs(iniMs);
		if (iniMs != g_effectiveMs && g_effectiveMs > 0 && a_log) {
			a_log("PAPYRUS_VM stack_dump_timeout=clamp (ini %d -> applied %d)", iniMs, g_effectiveMs);
		}
		Settings::Get().stackDumpTimeoutMs = g_effectiveMs;

		if (g_effectiveMs < 0) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Disabled, "ini -1 vanilla");
			}
			return true;
		}
		if (g_effectiveMs == 0) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Disabled, "ini 0 disables patch");
			}
			return true;
		}
		if (!stackdump_codegen::ShouldApplyPatch(g_effectiveMs)) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Disabled, "5000 ms vanilla equivalent (no patch)");
			}
			return true;
		}

		g_site = RELOCATION_ID(53195, 54006).address() + 0x6E;

		const auto vanillaSpan = std::span<const std::uint8_t>{ kSeVanillaAdd, kPatchSize };

		if (a_phase == PatchPhase::Validate) {
			if (!patchutil::ValidateVanillaOrAbort(a_log, "stack_dump_timeout", g_site, vanillaSpan)) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "vanilla signature");
				return false;
			}
			g_willApply = true;
			return true;
		}

		if (a_phase == PatchPhase::Prepare) {
			if (!g_willApply) return true;
			patchutil::ReserveRollback(1);
			g_expected = stackdump_codegen::MakeAddEaxImm32(static_cast<std::uint32_t>(g_effectiveMs));
			return true;
		}

		if (a_phase == PatchPhase::Apply) {
			if (!g_willApply) return true;

			if (!patchutil::RevalidateVanillaBeforeWrite(a_log, "stack_dump_timeout", g_site, vanillaSpan)) {
				RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "vanilla re-check before write");
				return false;
			}

			const auto saved = patchutil::Save(g_site, kPatchSize);
			if (!saved.ValidForRollback() || saved.size != kPatchSize) {
				RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "save original bytes or page protect");
				return false;
			}
			patchutil::PushRollback(saved);

			if (!patchutil::WriteBytes(a_log, "stack_dump_timeout", g_site, g_expected)) {
				RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "write");
				return false;
			}
			return true;
		}

		if (a_phase == PatchPhase::Verify) {
			if (!g_willApply) return true;

			if (!patchutil::BytesMatch(g_site, g_expected)) {
				if (a_log) a_log("PAPYRUS_VM stack_dump_timeout=verify FAIL (readback mismatch)");
				RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "verify readback");
				return false;
			}
			RecordPatch("stack_dump_timeout", PatchOutcome::Applied, nullptr);
			if (a_log) {
				a_log("PAPYRUS_VM stack_dump_timeout applied ms=%d (ini=%d) site=%p", g_effectiveMs, iniMs,
					reinterpret_cast<void*>(g_site));
			}
			return true;
		}

		return true;
	}
}