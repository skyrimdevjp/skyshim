#include "stack_dump_codegen.h"

#include <algorithm>

namespace skyshim::papyrusvm::stackdump_codegen
{
	int EffectiveTimeoutMs(int a_ini)
	{
		if (a_ini < 0) return -1;
		if (a_ini == 0) return 0;
		return (std::min)(a_ini, kMaxMs);
	}

	bool ShouldApplyPatch(int a_effectiveMs) { return a_effectiveMs > 0 && a_effectiveMs != kVanillaMs; }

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