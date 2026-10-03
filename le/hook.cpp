#include "hook.h"

#include <windows.h>

namespace skyshim::le::hook
{
	bool WriteCall(std::uintptr_t a_site, std::uintptr_t a_expectedTarget, std::uintptr_t a_newTarget, const char* a_tag, void (*a_log)(const char*, ...))
	{
		auto* p = reinterpret_cast<unsigned char*>(a_site);
		const auto rel = *reinterpret_cast<std::int32_t*>(p + 1);
		const auto target = a_site + 5 + rel;
		if (p[0] != 0xE8 || target != a_expectedTarget) {
			a_log("%s=FAIL (site %08X: byte %02X target %08X, expected E8 -> %08X)", a_tag, static_cast<unsigned>(a_site), p[0], static_cast<unsigned>(target), static_cast<unsigned>(a_expectedTarget));
			return false;
		}
		DWORD old;
		if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) { a_log("%s=FAIL VirtualProtect %lu", a_tag, GetLastError()); return false; }
		*reinterpret_cast<std::int32_t*>(p + 1) = static_cast<std::int32_t>(a_newTarget - (a_site + 5));
		VirtualProtect(p, 5, old, &old);
		FlushInstructionCache(GetCurrentProcess(), p, 5);
		a_log("%s=PASS site=%08X original=%08X", a_tag, static_cast<unsigned>(a_site), static_cast<unsigned>(a_expectedTarget));
		return true;
	}
}
