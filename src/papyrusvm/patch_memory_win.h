#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace skyshim::papyrusvm::patchmemory
{
	using PatchLogFn = void (*)(const char* fmt, ...);

	[[nodiscard]] bool SpanFitsSinglePage(std::uintptr_t a_address, std::size_t a_length);

	[[nodiscard]] bool QueryPageProtection(std::uintptr_t a_address, std::uint32_t* a_outProt);

	[[nodiscard]] bool ProtectionMatches(std::uintptr_t a_address, std::uint32_t a_expected, PatchLogFn a_log, const char* a_label);

	[[nodiscard]] bool WriteSpan(std::uintptr_t a_dst, std::span<const std::uint8_t> a_src, PatchLogFn a_log, const char* a_label);
}