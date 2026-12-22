#include "hook_util.h"
#include "install.h"
#include "patch_report.h"
#include "patch_util.h"
#include "settings.h"

#include "REL/Relocation.h"
#include "RE/Skyrim.h"
#include "RE/S/Script.h"
#include "SKSE/Trampoline.h"

#include <xbyak/xbyak.h>

namespace skyshim::papyrusvm
{
	namespace
	{
		constexpr std::uint8_t kSeSaveCall[] = { 0xE8, 0x85, 0x9C, 0xFF, 0xFF };
		constexpr std::uint8_t kSeDumpCall[] = { 0xE8, 0xDF, 0x99, 0xFF, 0xFF };

		std::uintptr_t g_saveSite{ 0 };
		std::uintptr_t g_dumpSite{ 0 };
		bool           g_willApply{ false };

		void ApplyFrozenFlag(RE::SkyrimVM* a_vm, bool a_frozen)
		{
			if (!RE::Script::GetProcessScripts()) {
				return;
			}
			a_vm->frozenLock.Lock();
			a_vm->isFrozen = a_frozen;
			a_vm->frozenLock.Unlock();
		}

		struct SaveFrozenHook
		{
			static void Hook(RE::SkyrimVM* a_vm, bool a_frozen) { ApplyFrozenFlag(a_vm, a_frozen); }
		};

		struct DumpFrozenHook
		{
			static void Hook(RE::SkyrimVM* a_vm, bool a_frozen) { ApplyFrozenFlag(a_vm, a_frozen); }
			static inline decltype(&Hook) original{ nullptr };
		};

		struct IndirectJump : Xbyak::CodeGenerator
		{
			explicit IndirectJump(std::uintptr_t a_target)
			{
				Xbyak::Label lbl;
				jmp(ptr[rip + lbl]);
				L(lbl);
				dq(a_target);
			}
		};
	}

	bool RunToggleScriptFix(LogFn a_log, PatchPhase a_phase)
	{
		if (!Settings::Get().fixToggleScriptsSave) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("toggle_scripts", PatchOutcome::Disabled, "ini off (default)");
			}
			return true;
		}

		g_saveSite = RELOCATION_ID(53205, 54016).address() + 0x46;
		g_dumpSite = RELOCATION_ID(53209, 54020).address() + 0xCC;

#if defined(SKYRIM_SUPPORT_AE)
		if (REL::Module::IsAE()) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("toggle_scripts", PatchOutcome::Failed, "AE byte signature not verified yet");
			}
			return false;
		}
#endif

		if (a_phase == PatchPhase::Validate) {
			const auto saveSig = std::span<const std::uint8_t>{ kSeSaveCall, sizeof(kSeSaveCall) };
			const auto dumpSig = std::span<const std::uint8_t>{ kSeDumpCall, sizeof(kSeDumpCall) };
			if (!patchutil::ValidateVanillaOrAbort(a_log, "toggle_scripts_save", g_saveSite, saveSig)) {
				g_willApply = false;
				RecordPatch("toggle_scripts", PatchOutcome::Failed, "save site");
				return false;
			}
			if (!patchutil::ValidateVanillaOrAbort(a_log, "toggle_scripts_dump", g_dumpSite, dumpSig)) {
				g_willApply = false;
				RecordPatch("toggle_scripts", PatchOutcome::Failed, "dump site");
				return false;
			}
			g_willApply = true;
			return true;
		}

		if (!g_willApply) return true;

		auto& tramp = Trampoline();
		patchutil::PushRollback(patchutil::Save(g_saveSite, 5));
		patchutil::PushRollback(patchutil::Save(g_dumpSite, 5));

		{
			IndirectJump cave(reinterpret_cast<std::uintptr_t>(&SaveFrozenHook::Hook));
			const auto ptr = tramp.allocate(cave);
			if (!ptr) {
				patchutil::RollbackAll(a_log);
				RecordPatch("toggle_scripts", PatchOutcome::Failed, "tramp save");
				return false;
			}
			tramp.write_branch<5>(g_saveSite, ptr);
		}
		DumpFrozenHook::original = reinterpret_cast<decltype(DumpFrozenHook::original)>(
			tramp.write_call<5>(g_dumpSite, reinterpret_cast<std::uintptr_t>(&DumpFrozenHook::Hook)));
		RecordPatch("toggle_scripts", PatchOutcome::Applied, nullptr);
		if (a_log) a_log("PAPYRUS_VM toggle_scripts applied");
		return true;
	}
}