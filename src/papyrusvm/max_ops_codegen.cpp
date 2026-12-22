#include "max_ops_codegen.h"

#include <algorithm>
#include <cstring>

namespace skyshim::papyrusvm::maxops_codegen
{
	namespace
	{
		constexpr std::int64_t kRel32Min = -2147483648LL;
		constexpr std::int64_t kRel32Max = 2147483647LL;

		bool Emit(std::uint8_t* a_out, std::size_t a_cap, std::size_t& a_off, const void* a_p, std::size_t a_n)
		{
			if (a_off + a_n > a_cap) return false;
			std::memcpy(a_out + a_off, a_p, a_n);
			a_off += a_n;
			return true;
		}
	}

	std::uint32_t EffectiveLimit(std::uint32_t a_ini)
	{
		if (a_ini == 0) return 0;
		if (a_ini < kVanillaLimit) return kVanillaLimit;
		if (a_ini > kMaxLimit) return kMaxLimit;
		return a_ini;
	}

	bool ShouldApplyPatch(std::uint32_t a_effective)
	{
		return a_effective != 0 && a_effective != kVanillaLimit;
	}

	bool UsesTrampoline(std::uint32_t a_effective) { return a_effective > 127; }

	BuildStatus TryEncodeRel32(std::uintptr_t a_branchEnd, std::uintptr_t a_target, std::int32_t* a_outRel)
	{
		if (!a_outRel) return BuildStatus::BadLimit;
		const auto delta = static_cast<std::int64_t>(a_target) - static_cast<std::int64_t>(a_branchEnd);
		if (delta < kRel32Min || delta > kRel32Max) {
			return BuildStatus::Rel32OutOfRange;
		}
		*a_outRel = static_cast<std::int32_t>(delta);
		return BuildStatus::Ok;
	}

	BuildResult BuildCave(std::uintptr_t a_caveAddr, std::uint32_t a_limit, std::uintptr_t a_loopHead, std::uintptr_t a_loopExit,
		std::uint8_t* a_out, std::size_t a_cap)
	{
		BuildResult r{};
		if (a_limit <= 127 || a_limit > kMaxLimit) {
			r.status = BuildStatus::BadLimit;
			return r;
		}
		if (!a_out) {
			r.status = BuildStatus::BufferTooSmall;
			return r;
		}
		if (a_cap < kCaveSize) {
			r.status = BuildStatus::BufferTooSmall;
			return r;
		}

		std::size_t off = 0;
		const std::uint8_t incR14[] = { 0x41, 0xFF, 0xC6 };
		const std::uint8_t cmpHdr[] = { 0x41, 0x81, 0xFE };
		const std::uint8_t movR8[] = { 0x41, 0xB8, 0x08, 0x2A, 0x00, 0x00 };
		const std::uint8_t jbHdr[] = { 0x0F, 0x82 };
		const std::uint8_t jmpHdr[] = { 0xE9 };

		if (!Emit(a_out, a_cap, off, incR14, sizeof(incR14)) || !Emit(a_out, a_cap, off, cmpHdr, sizeof(cmpHdr)) ||
			!Emit(a_out, a_cap, off, &a_limit, sizeof(a_limit)) || !Emit(a_out, a_cap, off, movR8, sizeof(movR8)) ||
			!Emit(a_out, a_cap, off, jbHdr, sizeof(jbHdr))) {
			r.status = BuildStatus::BufferTooSmall;
			return r;
		}

		const std::uintptr_t jbEnd = a_caveAddr + off + 4;
		std::int32_t         jbRel{};
		if (TryEncodeRel32(jbEnd, a_loopHead, &jbRel) != BuildStatus::Ok) {
			r.status = BuildStatus::Rel32OutOfRange;
			return r;
		}
		if (!Emit(a_out, a_cap, off, &jbRel, sizeof(jbRel)) || !Emit(a_out, a_cap, off, jmpHdr, sizeof(jmpHdr))) {
			r.status = BuildStatus::BufferTooSmall;
			return r;
		}

		const std::uintptr_t jmpEnd = a_caveAddr + off + 4;
		std::int32_t         jmpRel{};
		if (TryEncodeRel32(jmpEnd, a_loopExit, &jmpRel) != BuildStatus::Ok) {
			r.status = BuildStatus::Rel32OutOfRange;
			return r;
		}
		if (!Emit(a_out, a_cap, off, &jmpRel, sizeof(jmpRel))) {
			r.status = BuildStatus::BufferTooSmall;
			return r;
		}

		if (off != kCaveSize) {
			r.status = BuildStatus::BadLimit;
			return r;
		}

		r.status = BuildStatus::Ok;
		r.size = off;
		return r;
	}

	BuildResult BuildInlineImm8(std::uint32_t a_limit, const std::uint8_t* a_vanilla19, std::uint8_t* a_out, std::size_t a_cap)
	{
		BuildResult r{};
		if (a_limit <= kVanillaLimit || a_limit > 127 || !a_vanilla19) {
			r.status = BuildStatus::BadLimit;
			return r;
		}
		if (!a_out) {
			r.status = BuildStatus::BufferTooSmall;
			return r;
		}
		if (a_cap < kInlinePatchSize) {
			r.status = BuildStatus::BufferTooSmall;
			return r;
		}
		std::memcpy(a_out, a_vanilla19, kInlinePatchSize);
		a_out[6] = static_cast<std::uint8_t>(a_limit);
		r.status = BuildStatus::Ok;
		r.size = kInlinePatchSize;
		return r;
	}

	BuildResult BuildPatchSiteJmp(std::uintptr_t a_patchSite, std::uintptr_t a_caveAddr, std::uint8_t a_nopSpan, std::uint8_t* a_out,
		std::size_t a_cap)
	{
		BuildResult r{};
		if (a_nopSpan < 5 || a_cap < a_nopSpan) {
			r.status = BuildStatus::BufferTooSmall;
			return r;
		}
		if (!a_out) {
			r.status = BuildStatus::BufferTooSmall;
			return r;
		}
		std::memset(a_out, 0x90, a_nopSpan);
		a_out[0] = 0xE9;
		const std::uintptr_t branchEnd = a_patchSite + 5;
		std::int32_t         rel{};
		if (TryEncodeRel32(branchEnd, a_caveAddr, &rel) != BuildStatus::Ok) {
			r.status = BuildStatus::Rel32OutOfRange;
			return r;
		}
		std::memcpy(a_out + 1, &rel, sizeof(rel));
		r.status = BuildStatus::Ok;
		r.size = a_nopSpan;
		return r;
	}

	bool VerifyCaveRel32(const std::uint8_t* a_cave, std::size_t a_len, std::uintptr_t a_caveAddr, std::uintptr_t a_loopHead,
		std::uintptr_t a_loopExit)
	{
		if (!a_cave || a_len < kCaveSize) return false;
		std::int32_t jbRel{};
		std::memcpy(&jbRel, a_cave + 18, sizeof(jbRel));
		const std::uintptr_t jbEnd = a_caveAddr + 22;
		if (jbEnd + static_cast<std::intptr_t>(jbRel) != a_loopHead) return false;

		std::int32_t jmpRel{};
		std::memcpy(&jmpRel, a_cave + 23, sizeof(jmpRel));
		const std::uintptr_t jmpEnd = a_caveAddr + 27;
		return jmpEnd + static_cast<std::intptr_t>(jmpRel) == a_loopExit;
	}

	bool VerifyPatchSiteJmp(const std::uint8_t* a_site, std::size_t a_len, std::uintptr_t a_patchSite, std::uintptr_t a_caveAddr)
	{
		if (!a_site || a_len < 5 || a_site[0] != 0xE9) return false;
		std::int32_t rel{};
		std::memcpy(&rel, a_site + 1, sizeof(rel));
		return a_patchSite + 5 + static_cast<std::intptr_t>(rel) == a_caveAddr;
	}
}