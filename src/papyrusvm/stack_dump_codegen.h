#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace skyshim::papyrusvm::stackdump_codegen
{
	inline constexpr int         kVanillaMs = 5000;
	inline constexpr int         kMaxMs = 50'000'000;
	inline constexpr std::size_t kPatchSize = 5;

	[[nodiscard]] int EffectiveTimeoutMs(int a_ini);

	[[nodiscard]] bool ShouldApplyPatch(int a_effectiveMs);

	[[nodiscard]] std::array<std::uint8_t, kPatchSize> MakeAddEaxImm32(std::uint32_t a_imm);
}