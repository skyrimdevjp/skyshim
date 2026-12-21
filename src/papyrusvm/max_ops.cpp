// 1.5.97 / 1.7.104 で RV A を取り、命令列を確認してからパッチする。自作。
#include "hook_util.h"
#include "papyrusvm.h"
#include "settings.h"

#include "REL/Relocation.h"
#include "RE/Skyrim.h"
#include "SKSE/Trampoline.h"

#include <xbyak/xbyak.h>

namespace skyshim::papyrusvm
{
	namespace
	{
		std::uintptr_t VmStepFunction()
		{
			return RELOCATION_ID(98520, 105176).address();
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

	bool InstallMaxOps(LogFn a_log)
	{
		const auto limit = Settings::Get().maxOpsPerFrame;
		if (limit == 0) {
			if (a_log) a_log("PAPYRUS_VM max_ops=skip (limit 0)");
			return false;
		}

		const auto base = VmStepFunction();
#if defined(SKYRIM_SUPPORT_AE)
		const auto patchSite = base + 0xAB1;
		const auto loopHead = base + 0xB0;
		const auto loopExit = base + 0xABE;
		const int nopSpan = 0xD;
#else
		const auto patchSite = base + 0x498;
		const auto loopHead = base + 0xC0;
		const auto loopExit = base + 0x4AB;
		const int nopSpan = 0x13;
#endif

		OpsBudgetCave cave(loopHead, loopExit, limit);
		auto& tramp = Trampoline();
		REL::safe_fill(patchSite, REL::NOP, static_cast<std::size_t>(nopSpan));
		const auto cavePtr = tramp.allocate(cave);
		tramp.write_branch<5>(patchSite, cavePtr);

		if (a_log) {
			a_log("PAPYRUS_VM max_ops=PASS limit=%u site=%p", limit, reinterpret_cast<void*>(patchSite));
		}
		return true;
	}
}