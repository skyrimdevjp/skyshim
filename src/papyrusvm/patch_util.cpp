#include "RE/Skyrim.h"

#include "patch_util.h"

#include "patch_memory_win.h"
#include "patch_write_policy.h"
#include "unrecoverable_state.h"

#include <Windows.h>

#include <cstring>
#include <vector>

namespace skyshim::papyrusvm::patchutil
{
	namespace
	{
		std::vector<SavedSite>& RollbackStack()
		{
			static std::vector<SavedSite> stack;
			return stack;
		}

		bool g_patchInstallFailed{ false };

		bool PageOkForReadExecute(DWORD a_protect, LogFn a_log, std::uintptr_t a_p)
		{
			if (a_protect & PAGE_GUARD) {
				if (a_log) a_log("PAPYRUS_VM address=FAIL (PAGE_GUARD at %p)", reinterpret_cast<void*>(a_p));
				return false;
			}
			if ((a_protect & 0xFF) == PAGE_NOACCESS) {
				if (a_log) a_log("PAPYRUS_VM address=FAIL (PAGE_NOACCESS at %p)", reinterpret_cast<void*>(a_p));
				return false;
			}
			const DWORD prot = a_protect & ~(PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE);
			if (prot == PAGE_EXECUTE) {
				if (a_log) a_log("PAPYRUS_VM address=FAIL (PAGE_EXECUTE without read at %p)", reinterpret_cast<void*>(a_p));
				return false;
			}
			const bool execRead = prot == PAGE_EXECUTE_READ || prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY;
			if (!execRead) {
				if (a_log) a_log("PAPYRUS_VM address=FAIL (not read+exec %p prot=0x%lx)", reinterpret_cast<void*>(a_p), a_protect);
				return false;
			}
			return true;
		}

		bool SafeWriteSpan(std::uintptr_t a_dst, std::span<const std::uint8_t> a_src, patchmemory::WriteIntent a_intent,
			std::uint32_t a_expectedProtectRaw, LogFn a_log, const char* a_label)
		{
			const auto outcome = patchmemory::WriteSpan(a_dst, a_src, a_intent, a_expectedProtectRaw, a_log, a_label);
			bool unrec = false;
			patchwrite::ApplyOutcome(outcome, a_intent, unrec, g_patchInstallFailed);
			if (unrec) {
				SetUnrecoverablePatchState(true);
			}
			return outcome.ok;
		}
	}

	bool SupportedRuntime(LogFn a_log)
	{
#if defined(SKYRIM_SUPPORT_AE)
		if (REL::Module::IsAE()) {
			if (a_log) a_log("PAPYRUS_VM runtime=FAIL (AE unsupported until on-device verification)");
			return false;
		}
#endif
		const auto ver = REL::Module::get().version();
		if (ver != SKSE::RUNTIME_SSE_1_5_97) {
			if (a_log) a_log("PAPYRUS_VM runtime=FAIL (SE build supports 1.5.97 only; got %s)", ver.string().c_str());
			return false;
		}
		return true;
	}

	bool AddressInExecutableMemory(std::uintptr_t a_address, std::size_t a_length, LogFn a_log)
	{
		if (a_address == 0 || a_length == 0 || a_length > kMaxPatchSpan) {
			if (a_log) a_log("PAPYRUS_VM address=FAIL (invalid span %p len=%zu)", reinterpret_cast<void*>(a_address), a_length);
			return false;
		}

		const std::uintptr_t end = a_address + a_length;
		if (end < a_address) {
			if (a_log) a_log("PAPYRUS_VM address=FAIL (overflow %p len=%zu)", reinterpret_cast<void*>(a_address), a_length);
			return false;
		}

		MEMORY_BASIC_INFORMATION mbi{};
		for (std::uintptr_t p = a_address; p < end; p = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize) {
			if (!VirtualQuery(reinterpret_cast<const void*>(p), &mbi, sizeof(mbi))) {
				if (a_log) a_log("PAPYRUS_VM address=FAIL (VirtualQuery %p)", reinterpret_cast<void*>(p));
				return false;
			}
			if (mbi.State != MEM_COMMIT) {
				if (a_log) a_log("PAPYRUS_VM address=FAIL (not committed %p)", reinterpret_cast<void*>(p));
				return false;
			}
			if (!PageOkForReadExecute(mbi.Protect, a_log, p)) {
				return false;
			}
		}
		return true;
	}

	bool AddressInExecutableModule(std::uintptr_t a_address, std::size_t a_length, LogFn a_log)
	{
		const auto           text = REL::Module::get().segment(REL::Segment::textx);
		const std::uintptr_t textBegin = text.address();
		const std::uintptr_t textEnd = textBegin + text.size();
		const std::uintptr_t end = a_address + a_length;
		if (a_address < textBegin || end < a_address || end > textEnd) {
			if (a_log) {
				a_log("PAPYRUS_VM address=FAIL (%p not in .text [%p,%p))", reinterpret_cast<void*>(a_address),
					reinterpret_cast<void*>(textBegin), reinterpret_cast<void*>(textEnd));
			}
			return false;
		}
		return AddressInExecutableMemory(a_address, a_length, a_log);
	}

	bool ValidateBranchTarget(std::uintptr_t a_target, LogFn a_log, const char* a_label)
	{
		if (!AddressInExecutableModule(a_target, 1, a_log)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (branch target %p)", a_label, reinterpret_cast<void*>(a_target));
			return false;
		}
		return true;
	}

	bool BytesMatch(std::uintptr_t a_site, std::span<const std::uint8_t> a_expected)
	{
		if (a_expected.empty()) return false;
		return std::memcmp(reinterpret_cast<const void*>(a_site), a_expected.data(), a_expected.size()) == 0;
	}

	bool SiteLooksPatched(std::uintptr_t a_site, std::size_t a_len)
	{
		const auto* p = reinterpret_cast<const std::uint8_t*>(a_site);
		if (!p || a_len == 0) return true;
		if (p[0] == 0xE9 || p[0] == 0xEB) return true;
		for (std::size_t i = 0; i < a_len; ++i) {
			if (p[i] != 0x90) return false;
		}
		return a_len >= 5;
	}

	bool ValidateVanillaOrAbort(LogFn a_log, const char* a_label, std::uintptr_t a_site, std::span<const std::uint8_t> a_expected)
	{
		if (!AddressInExecutableModule(a_site, a_expected.size(), a_log)) {
			if (a_log) a_log("PAPYRUS_VM %s=validate FAIL (address check)", a_label);
			return false;
		}
		if (a_expected.empty()) {
			if (a_log) a_log("PAPYRUS_VM %s=validate FAIL (empty signature)", a_label);
			return false;
		}
		if (SiteLooksPatched(a_site, a_expected.size())) {
			if (a_log) {
				a_log("PAPYRUS_VM %s=validate FAIL (site %p looks already patched / conflict)", a_label, reinterpret_cast<void*>(a_site));
			}
			return false;
		}
		if (!BytesMatch(a_site, a_expected)) {
			if (a_log) {
				a_log("PAPYRUS_VM %s=validate FAIL (bytes at %p do not match 1.5.97 signature)", a_label, reinterpret_cast<void*>(a_site));
			}
			return false;
		}
		return true;
	}

	bool RevalidateVanillaBeforeWrite(LogFn a_log, const char* a_label, std::uintptr_t a_site, std::span<const std::uint8_t> a_expected)
	{
		return ValidateVanillaOrAbort(a_log, a_label, a_site, a_expected);
	}

	SavedSite Save(std::uintptr_t a_site, std::size_t a_size)
	{
		SavedSite s{};
		if (a_size > kMaxPatchSpan || a_size == 0) return s;
		if (!patchmemory::SpanFitsSinglePage(a_site, a_size)) return s;
		if (!AddressInExecutableModule(a_site, a_size, nullptr)) return s;
		if (!patchmemory::CapturePageProtection(a_site, &s.page_protect_raw)) return s;
		s.address = a_site;
		s.size = a_size;
		s.page_protect_valid = true;
		std::memcpy(s.bytes.data(), reinterpret_cast<const void*>(a_site), a_size);
		return s;
	}

	bool RestoreAndVerify(const SavedSite& a_site, LogFn a_log)
	{
		if (!a_site.address || !a_site.size) return true;
		if (!a_site.page_protect_valid || a_site.page_protect_raw == 0) {
			if (a_log) a_log("PAPYRUS_VM rollback=FAIL (missing saved page protection %p)", reinterpret_cast<void*>(a_site.address));
			SetUnrecoverablePatchState(true);
			return false;
		}
		if (!AddressInExecutableModule(a_site.address, a_site.size, a_log)) return false;
		const auto span = std::span<const std::uint8_t>{ a_site.bytes.data(), a_site.size };
		if (!SafeWriteSpan(a_site.address, span, patchmemory::WriteIntent::Rollback, a_site.page_protect_raw, a_log, "rollback")) {
			return false;
		}
		if (!BytesMatch(a_site.address, span)) {
			if (a_log) {
				a_log("PAPYRUS_VM rollback=FAIL (readback mismatch at %p)", reinterpret_cast<void*>(a_site.address));
			}
			SetUnrecoverablePatchState(true);
			return false;
		}
		return true;
	}

	bool WriteTrampolineBytes(LogFn a_log, const char* a_label, std::uintptr_t a_site, std::span<const std::uint8_t> a_bytes)
	{
		if (a_bytes.empty() || a_bytes.size() > kMaxPatchSpan) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (invalid write span)", a_label);
			g_patchInstallFailed = true;
			return false;
		}
		if (!patchmemory::SpanFitsSinglePage(a_site, a_bytes.size())) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (span not in single page %p)", a_label, reinterpret_cast<void*>(a_site));
			g_patchInstallFailed = true;
			return false;
		}
		if (!AddressInExecutableMemory(a_site, a_bytes.size(), a_log)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (trampoline address check)", a_label);
			g_patchInstallFailed = true;
			return false;
		}
		std::uint32_t protBefore{};
		if (!patchmemory::CapturePageProtection(a_site, &protBefore)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (capture page protection %p)", a_label, reinterpret_cast<void*>(a_site));
			g_patchInstallFailed = true;
			return false;
		}
		return SafeWriteSpan(a_site, a_bytes, patchmemory::WriteIntent::Install, protBefore, a_log, a_label);
	}

	bool WriteBytes(LogFn a_log, const char* a_label, std::uintptr_t a_site, std::span<const std::uint8_t> a_bytes)
	{
		if (a_bytes.empty() || a_bytes.size() > kMaxPatchSpan) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (invalid write span)", a_label);
			g_patchInstallFailed = true;
			return false;
		}
		if (!patchmemory::SpanFitsSinglePage(a_site, a_bytes.size())) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (span not in single page %p)", a_label, reinterpret_cast<void*>(a_site));
			g_patchInstallFailed = true;
			return false;
		}
		if (!AddressInExecutableModule(a_site, a_bytes.size(), a_log)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (address check before write)", a_label);
			g_patchInstallFailed = true;
			return false;
		}
		std::uint32_t protBefore{};
		if (!patchmemory::CapturePageProtection(a_site, &protBefore)) {
			if (a_log) a_log("PAPYRUS_VM %s=FAIL (capture page protection %p)", a_label, reinterpret_cast<void*>(a_site));
			g_patchInstallFailed = true;
			return false;
		}
		return SafeWriteSpan(a_site, a_bytes, patchmemory::WriteIntent::Install, protBefore, a_log, a_label);
	}

	void ReserveRollback(std::size_t a_slots) { RollbackStack().reserve(a_slots); }

	void ClearRollback()
	{
		RollbackStack().clear();
		SetUnrecoverablePatchState(false);
		g_patchInstallFailed = false;
	}

	void PushRollback(SavedSite a_site)
	{
		if (a_site.ValidForRollback()) RollbackStack().push_back(a_site);
	}

	bool RollbackAll(LogFn a_log)
	{
		auto& stack = RollbackStack();
		bool  ok = true;
		while (!stack.empty()) {
			const auto site = stack.back();
			if (!RestoreAndVerify(site, a_log)) {
				ok = false;
				SetUnrecoverablePatchState(true);
				break;
			}
			stack.pop_back();
		}
		if (a_log) a_log("PAPYRUS_VM rollback=%s", ok ? "verified" : "FAILED (site retained on stack)");
		return ok;
	}

	bool UnrecoverableRollback() { return UnrecoverablePatchState(); }

	bool HadPatchInstallFailure() { return g_patchInstallFailed; }

	PatchTransaction::PatchTransaction() { ClearRollback(); }

	PatchTransaction::~PatchTransaction()
	{
		if (_committed || _rolledBack) {
			return;
		}
		if (!RollbackAll(nullptr)) {
			SetUnrecoverablePatchState(true);
		}
	}

	bool PatchTransaction::Rollback(LogFn a_log)
	{
		if (_committed || _rolledBack) {
			return !UnrecoverablePatchState();
		}
		_rolledBack = true;
		if (!RollbackAll(a_log)) {
			return false;
		}
		return true;
	}

	void PatchTransaction::Commit()
	{
		_committed = true;
		ClearRollback();
	}
}