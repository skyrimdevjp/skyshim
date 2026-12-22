#pragma once

#include <cstddef>
#include <cstdint>

namespace skyshim::papyrusvm::maxops_codegen
{
	inline constexpr std::size_t kCaveSize = 27;
	inline constexpr std::size_t kInlinePatchSize = 19;
	inline constexpr std::uint32_t kVanillaLimit = 100;
	inline constexpr std::uint32_t kMaxLimit = 2000;
	inline constexpr std::uint32_t kMovR8Imm = 10760;

	enum class BuildStatus
	{
		Ok,
		BadLimit,
		BufferTooSmall,
		Rel32OutOfRange,
	};

	struct BuildResult
	{
		BuildStatus status{ BuildStatus::BadLimit };
		std::size_t size{ 0 };
	};

	[[nodiscard]] std::uint32_t EffectiveLimit(std::uint32_t a_ini);
	[[nodiscard]] bool            ShouldApplyPatch(std::uint32_t a_effective);
	[[nodiscard]] bool            UsesTrampoline(std::uint32_t a_effective);

	[[nodiscard]] BuildStatus TryEncodeRel32(std::uintptr_t a_branchEnd, std::uintptr_t a_target, std::int32_t* a_outRel);

	[[nodiscard]] BuildResult BuildCave(std::uintptr_t a_caveAddr, std::uint32_t a_limit, std::uintptr_t a_loopHead, std::uintptr_t a_loopExit,
		std::uint8_t* a_out, std::size_t a_cap);

	[[nodiscard]] BuildResult BuildInlineImm8(std::uint32_t a_limit, const std::uint8_t* a_vanilla19, std::uint8_t* a_out, std::size_t a_cap);

	[[nodiscard]] BuildResult BuildPatchSiteJmp(std::uintptr_t a_patchSite, std::uintptr_t a_caveAddr, std::uint8_t a_nopSpan, std::uint8_t* a_out,
		std::size_t a_cap);

	[[nodiscard]] bool VerifyCaveRel32(const std::uint8_t* a_cave, std::size_t a_len, std::uintptr_t a_caveAddr, std::uintptr_t a_loopHead,
		std::uintptr_t a_loopExit);

	[[nodiscard]] bool VerifyPatchSiteJmp(const std::uint8_t* a_site, std::size_t a_len, std::uintptr_t a_patchSite, std::uintptr_t a_caveAddr);
}