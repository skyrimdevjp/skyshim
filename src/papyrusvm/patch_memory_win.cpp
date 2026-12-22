#include "patch_memory_win.h"

#include <Windows.h>

#include <cstring>

namespace skyshim::papyrusvm::patchmemory
{
	namespace
	{
		constexpr std::size_t kPageSize = 4096;

		test::InjectFailure g_inject{ test::InjectFailure::None };

		WriteOutcome Fail(WriteFailure a_f)
		{
			WriteOutcome o{};
			o.failure = a_f;
			return o;
		}
	}

	namespace test
	{
		void SetInjectFailure(InjectFailure a_failure) { g_inject = a_failure; }

		void ClearInjectFailure() { g_inject = InjectFailure::None; }

		InjectFailure GetInjectFailure() { return g_inject; }
	}

	bool SpanFitsSinglePage(std::uintptr_t a_address, std::size_t a_length)
	{
		if (a_length == 0 || a_length > kPageSize) return false;
		const std::uintptr_t end = a_address + a_length - 1;
		if (end < a_address) return false;
		return (a_address / kPageSize) == (end / kPageSize);
	}

	bool CapturePageProtection(std::uintptr_t a_address, std::uint32_t* a_outProtectRaw)
	{
		if (!a_outProtectRaw) return false;
		if (g_inject == test::InjectFailure::CaptureProtect) {
			return false;
		}
		MEMORY_BASIC_INFORMATION mbi{};
		if (!VirtualQuery(reinterpret_cast<const void*>(a_address), &mbi, sizeof(mbi))) {
			return false;
		}
		*a_outProtectRaw = static_cast<std::uint32_t>(mbi.Protect);
		return true;
	}

	bool ProtectionEquals(std::uintptr_t a_address, std::uint32_t a_expectedRaw, PatchLogFn a_log, const char* a_label)
	{
		std::uint32_t prot{};
		if (!CapturePageProtection(a_address, &prot)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (VirtualQuery protect %p)", a_label, reinterpret_cast<void*>(a_address));
			return false;
		}
		if (g_inject == test::InjectFailure::ProtectVerifyMismatch) {
			prot ^= 0x04;
		}
		if (prot != a_expectedRaw) {
			if (a_log) {
				a_log("PAPYRUS_VM %s=FAIL (protect mismatch %p expected=0x%x got=0x%x)", a_label, reinterpret_cast<void*>(a_address),
					a_expectedRaw, prot);
			}
			return false;
		}
		return true;
	}

	WriteOutcome WriteSpan(std::uintptr_t a_dst, std::span<const std::uint8_t> a_src, WriteIntent a_intent, std::uint32_t a_expectedProtectRaw,
		PatchLogFn a_log, const char* a_label)
	{
		if (a_src.empty() || !SpanFitsSinglePage(a_dst, a_src.size())) {
			if (a_log) {
				a_log("PAPYRUS_VM %s=FAIL (span not in single page %p len=%zu)", a_label, reinterpret_cast<void*>(a_dst), a_src.size());
			}
			return Fail(WriteFailure::InvalidSpan);
		}

		std::uint32_t protBefore{};
		if (!CapturePageProtection(a_dst, &protBefore)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (capture protect before write %p)", a_label, reinterpret_cast<void*>(a_dst));
			return Fail(WriteFailure::ProtectMakeWritable);
		}

		if (a_intent == WriteIntent::Rollback) {
			if (a_expectedProtectRaw == 0) {
				if (a_log) a_log("PAPYRUS_VM %s=FAIL (rollback missing saved protect %p)", a_label, reinterpret_cast<void*>(a_dst));
				return Fail(WriteFailure::ProtectVerify);
			}
		}

		const std::uint32_t restoreTarget =
			a_intent == WriteIntent::Rollback ? a_expectedProtectRaw : protBefore;

		if (g_inject == test::InjectFailure::ProtectMakeWritable) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (VirtualProtect writable %p injected)", a_label, reinterpret_cast<void*>(a_dst));
			return Fail(WriteFailure::ProtectMakeWritable);
		}

		DWORD previousProt{};
		if (!VirtualProtect(reinterpret_cast<void*>(a_dst), a_src.size(), PAGE_EXECUTE_READWRITE, &previousProt)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (VirtualProtect writable %p err=%lu)", a_label, reinterpret_cast<void*>(a_dst), GetLastError());
			return Fail(WriteFailure::ProtectMakeWritable);
		}

		std::memcpy(reinterpret_cast<void*>(a_dst), a_src.data(), a_src.size());

		if (g_inject == test::InjectFailure::ProtectRestore) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (VirtualProtect restore %p injected)", a_label, reinterpret_cast<void*>(a_dst));
			return Fail(WriteFailure::ProtectRestore);
		}

		DWORD discard{};
		if (!VirtualProtect(reinterpret_cast<void*>(a_dst), a_src.size(), restoreTarget, &discard)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (VirtualProtect restore %p err=%lu)", a_label, reinterpret_cast<void*>(a_dst), GetLastError());
			return Fail(WriteFailure::ProtectRestore);
		}
		(void)discard;

		if (!ProtectionEquals(a_dst, restoreTarget, a_log, a_label)) {
			return Fail(WriteFailure::ProtectVerify);
		}

		if (g_inject == test::InjectFailure::FlushCache) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (FlushInstructionCache %p injected)", a_label, reinterpret_cast<void*>(a_dst));
			return Fail(WriteFailure::FlushCache);
		}

		if (!FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(a_dst), a_src.size())) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (FlushInstructionCache %p err=%lu)", a_label, reinterpret_cast<void*>(a_dst), GetLastError());
			return Fail(WriteFailure::FlushCache);
		}

		WriteOutcome ok{};
		ok.ok = true;
		ok.failure = WriteFailure::None;
		return ok;
	}
}