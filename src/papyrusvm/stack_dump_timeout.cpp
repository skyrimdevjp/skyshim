#include "RE/Skyrim.h"

#include "install.h"
#include "patch_report.h"
#include "patch_util.h"
#include "settings.h"

#include "REL/Relocation.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace skyshim::papyrusvm
{
	namespace
	{
		// SE 1.5.97 @ id 53195 + 0x6E: add eax, imm32 (vanilla 5000)
		constexpr std::uint8_t kSeVanillaAdd[] = { 0x05, 0x88, 0x13, 0x00, 0x00 };
		constexpr std::size_t  kPatchSize = sizeof(kSeVanillaAdd);

		std::uintptr_t g_site{ 0 };
		int            g_effectiveMs{ 0 };
		bool           g_willApply{ false };
		std::array<std::uint8_t, kPatchSize> g_expected{};

		std::array<std::uint8_t, kPatchSize> MakeAddEaxImm32(std::uint32_t a_imm)
		{
			return {
				0x05,
				static_cast<std::uint8_t>(a_imm & 0xFF),
				static_cast<std::uint8_t>((a_imm >> 8) & 0xFF),
				static_cast<std::uint8_t>((a_imm >> 16) & 0xFF),
				static_cast<std::uint8_t>((a_imm >> 24) & 0xFF),
			};
		}
	}

	bool RunStackDumpTimeout(LogFn a_log, PatchPhase a_phase)
	{
		const int iniMs = Settings::Get().stackDumpTimeoutMs;

		if (iniMs < 0) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Disabled, "ini -1 vanilla");
			}
			return true;
		}
		if (iniMs == 0) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Disabled, "ini 0 disables patch");
			}
			return true;
		}

		g_effectiveMs = (std::min)(iniMs, 50'000'000);
		if (g_effectiveMs < 1) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "effective ms < 1");
			}
			return false;
		}

		if (iniMs != g_effectiveMs && a_log) {
			a_log("PAPYRUS_VM stack_dump_timeout=clamp (ini %d -> %d)", iniMs, g_effectiveMs);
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
			g_expected = MakeAddEaxImm32(static_cast<std::uint32_t>(g_effectiveMs));
			return true;
		}

		if (a_phase == PatchPhase::Apply) {
			if (!g_willApply) return true;

			if (!patchutil::RevalidateVanillaBeforeWrite(a_log, "stack_dump_timeout", g_site, vanillaSpan)) {
				RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "vanilla re-check before write");
				return false;
			}

			const auto saved = patchutil::Save(g_site, kPatchSize);
			if (!saved.address || saved.size != kPatchSize) {
				RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "save original bytes");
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