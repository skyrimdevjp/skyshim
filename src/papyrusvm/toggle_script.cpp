#include "hook_util.h"
#include "papyrusvm.h"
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
			static void Hook(RE::SkyrimVM* a_vm, bool a_frozen)
			{
				ApplyFrozenFlag(a_vm, a_frozen);
			}

			static inline decltype(&Hook) original{ nullptr };
		};

		struct DumpFrozenHook
		{
			static void Hook(RE::SkyrimVM* a_vm, bool a_frozen)
			{
				ApplyFrozenFlag(a_vm, a_frozen);
			}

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

	bool InstallToggleScriptFix(LogFn a_log)
	{
		if (!Settings::Get().fixToggleScriptsSave) {
			if (a_log) a_log("PAPYRUS_VM toggle_script=skip (disabled in ini)");
			return false;
		}

		auto& tramp = Trampoline();

		{
			const auto site = RELOCATION_ID(53205, 54016).address() + 0x46;
			IndirectJump cave(reinterpret_cast<std::uintptr_t>(&SaveFrozenHook::Hook));
			const auto ptr = tramp.allocate(cave);
			tramp.write_branch<5>(site, ptr);
		}
		{
			const auto site = RELOCATION_ID(53209, 54020).address() + 0xCC;
			DumpFrozenHook::original = reinterpret_cast<decltype(DumpFrozenHook::original)>(
				tramp.write_call<5>(site, reinterpret_cast<std::uintptr_t>(&DumpFrozenHook::Hook)));
		}

		if (a_log) a_log("PAPYRUS_VM toggle_script=PASS");
		return true;
	}
}