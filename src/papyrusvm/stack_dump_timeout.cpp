#include "RE/Skyrim.h"

#include "install.h"
#include "patch_report.h"
#include "patch_util.h"
#include "settings.h"

#include "REL/Relocation.h"

#include <algorithm>
#include <xbyak/xbyak.h>

namespace skyshim::papyrusvm
{
	namespace
	{
		// SE 1.5.97 @ id 53195 + 0x6E: add eax, 5000
		constexpr std::uint8_t kSeVanillaAdd[] = { 0x05, 0x88, 0x13, 0x00, 0x00 };
		constexpr std::size_t  kPatchSize = sizeof(kSeVanillaAdd);

		std::uintptr_t g_site{ 0 };
		int            g_ms{ 0 };
		bool           g_willApply{ false };
	}

	bool RunStackDumpTimeout(LogFn a_log, PatchPhase a_phase)
	{
		g_ms = Settings::Get().stackDumpTimeoutMs;
		if (g_ms < 0) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Disabled, "ini -1 vanilla");
			}
			return true;
		}
		if (g_ms == 0) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Disabled, "ini 0 disables patch");
			}
			return true;
		}

		g_ms = static_cast<int>((std::min)(g_ms, 50'000'000));
		if (g_ms < 1) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "effective ms < 1");
			}
			return false;
		}

		g_site = RELOCATION_ID(53195, 54006).address() + 0x6E;

		if (a_phase == PatchPhase::Validate) {
			const auto expected = std::span<const std::uint8_t>{ kSeVanillaAdd, kPatchSize };
			if (!patchutil::ValidateVanillaOrAbort(a_log, "stack_dump_timeout", g_site, expected)) {
				g_willApply = false;
				RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "vanilla signature");
				return false;
			}
			g_willApply = true;
			return true;
		}

		if (!g_willApply) return true;

		struct AddTimeout : Xbyak::CodeGenerator
		{
			explicit AddTimeout(int a_ms) { add(eax, a_ms); }
		};

		AddTimeout patch(g_ms);
		if (patch.getSize() != kPatchSize) {
			RecordPatch("stack_dump_timeout", PatchOutcome::Failed, "codegen size mismatch");
			if (a_log) {
				a_log("PAPYRUS_VM stack_dump_timeout=FAIL (xbyak size %zu expected %zu)", patch.getSize(), kPatchSize);
			}
			return false;
		}

		patchutil::PushRollback(patchutil::Save(g_site, kPatchSize));
		REL::safe_write(g_site, patch.getCode(), patch.getSize());
		if (!patchutil::BytesMatch(g_site, std::span<const std::uint8_t>{ patch.getCode(), patch.getSize() })) {
			if (a_log) a_log("PAPYRUS_VM stack_dump_timeout=FAIL (write readback)");
			return false;
		}
		RecordPatch("stack_dump_timeout", PatchOutcome::Applied, nullptr);
		if (a_log) a_log("PAPYRUS_VM stack_dump_timeout applied ms=%d site=%p", g_ms, reinterpret_cast<void*>(g_site));
		return true;
	}
}