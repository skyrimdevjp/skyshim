#include "patch_memory_win.h"

#include <Windows.h>

#include <cstring>

namespace skyshim::papyrusvm::patchmemory
{
	namespace
	{
		constexpr std::size_t kPageSize = 4096;

		std::uint32_t NormalizeProt(DWORD a_prot)
		{
			return static_cast<std::uint32_t>(a_prot & ~(PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE));
		}
	}

	bool SpanFitsSinglePage(std::uintptr_t a_address, std::size_t a_length)
	{
		if (a_length == 0 || a_length > kPageSize) return false;
		const std::uintptr_t end = a_address + a_length - 1;
		if (end < a_address) return false;
		return (a_address / kPageSize) == (end / kPageSize);
	}

	bool QueryPageProtection(std::uintptr_t a_address, std::uint32_t* a_outProt)
	{
		if (!a_outProt) return false;
		MEMORY_BASIC_INFORMATION mbi{};
		if (!VirtualQuery(reinterpret_cast<const void*>(a_address), &mbi, sizeof(mbi))) return false;
		*a_outProt = NormalizeProt(mbi.Protect);
		return true;
	}

	bool ProtectionMatches(std::uintptr_t a_address, std::uint32_t a_expected, PatchLogFn a_log, const char* a_label)
	{
		std::uint32_t prot{};
		if (!QueryPageProtection(a_address, &prot)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (VirtualQuery protect %p)", a_label, reinterpret_cast<void*>(a_address));
			return false;
		}
		if (prot != a_expected) {
			if (a_log) {
				a_log("PAPYRUS_VM %s=FAIL (protect mismatch %p expected=0x%x got=0x%x)", a_label, reinterpret_cast<void*>(a_address),
					a_expected, prot);
			}
			return false;
		}
		return true;
	}

	bool WriteSpan(std::uintptr_t a_dst, std::span<const std::uint8_t> a_src, PatchLogFn a_log, const char* a_label)
	{
		if (a_src.empty() || !SpanFitsSinglePage(a_dst, a_src.size())) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (span not in single page %p len=%zu)", a_label, reinterpret_cast<void*>(a_dst), a_src.size());
			return false;
		}

		DWORD previousProt{};
		if (!VirtualProtect(reinterpret_cast<void*>(a_dst), a_src.size(), PAGE_EXECUTE_READWRITE, &previousProt)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (VirtualProtect writable %p err=%lu)", a_label, reinterpret_cast<void*>(a_dst), GetLastError());
			return false;
		}
		const auto normalizedPrevious = NormalizeProt(previousProt);

		std::memcpy(reinterpret_cast<void*>(a_dst), a_src.data(), a_src.size());

		DWORD ignoredOldProt{};
		if (!VirtualProtect(reinterpret_cast<void*>(a_dst), a_src.size(), previousProt, &ignoredOldProt)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (VirtualProtect restore %p err=%lu)", a_label, reinterpret_cast<void*>(a_dst), GetLastError());
			return false;
		}
		(void)ignoredOldProt;

		if (!ProtectionMatches(a_dst, normalizedPrevious, a_log, a_label)) {
			return false;
		}
		if (!FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(a_dst), a_src.size())) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (FlushInstructionCache %p err=%lu)", a_label, reinterpret_cast<void*>(a_dst), GetLastError());
			return false;
		}
		return true;
	}
}