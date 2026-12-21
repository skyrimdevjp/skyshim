#include "RE/Skyrim.h"

#include "papyrusvm.h"
#include "settings.h"

#include <algorithm>
#include <xbyak/xbyak.h>

namespace skyshim::papyrusvm
{
	bool InstallStackDumpTimeout(LogFn a_log)
	{
		const int ms = Settings::Get().stackDumpTimeoutMs;
		if (ms < 0) {
			if (a_log) a_log("PAPYRUS_VM stack_dump_timeout=skip (ini -1, vanilla)");
			return false;
		}
		if (ms == 0) {
			if (a_log) a_log("PAPYRUS_VM stack_dump_timeout=skip (disable not implemented; use -1 or positive ms)");
			return false;
		}

		const auto capped = static_cast<int>((std::min)(ms, 50'000'000));
		const auto site = RELOCATION_ID(53195, 54006).address() + 0x6E;

		struct AddTimeout : Xbyak::CodeGenerator
		{
			explicit AddTimeout(int a_ms) { add(eax, a_ms); }
		};

		AddTimeout patch(capped);
		REL::safe_fill(site, REL::NOP, 5);
		REL::safe_write(site, patch.getCode(), patch.getSize());

		if (a_log) a_log("PAPYRUS_VM stack_dump_timeout=PASS ms=%d site=%p", capped, reinterpret_cast<void*>(site));
		return true;
	}
}