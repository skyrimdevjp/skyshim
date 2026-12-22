#include "RE/Skyrim.h"

#include "patch_util.h"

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

	bool AddressInExecutableModule(std::uintptr_t a_address, std::size_t a_length, LogFn a_log)
	{
		if (a_address == 0 || a_length == 0 || a_length > kMaxPatchSpan) {
			if (a_log) a_log("PAPYRUS_VM address=FAIL (invalid span %p len=%zu)", reinterpret_cast<void*>(a_address), a_length);
			return false;
		}

		const auto        base = REL::Module::get().base();
		const auto&       text = REL::Module::get().segment(REL::Segment::textx);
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
			const DWORD prot = mbi.Protect & ~(PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE);
			const bool exec = prot == PAGE_EXECUTE || prot == PAGE_EXECUTE_READ || prot == PAGE_EXECUTE_READWRITE ||
			                  prot == PAGE_EXECUTE_WRITECOPY;
			if (!exec) {
				if (a_log) a_log("PAPYRUS_VM address=FAIL (not executable %p prot=0x%lx)", reinterpret_cast<void*>(p), mbi.Protect);
				return false;
			}
		}
		(void)base;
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

	SavedSite Save(std::uintptr_t a_site, std::size_t a_size)
	{
		SavedSite s{};
		if (a_size > kMaxPatchSpan) return s;
		s.address = a_site;
		s.size = a_size;
		std::memcpy(s.bytes.data(), reinterpret_cast<const void*>(a_site), a_size);
		return s;
	}

	bool RestoreAndVerify(const SavedSite& a_site, LogFn a_log)
	{
		if (!a_site.address || !a_site.size) return true;
		REL::safe_write(a_site.address, a_site.bytes.data(), a_site.size);
		if (!BytesMatch(a_site.address, std::span<const std::uint8_t>{ a_site.bytes.data(), a_site.size })) {
			if (a_log) {
				a_log("PAPYRUS_VM rollback=FAIL (readback mismatch at %p)", reinterpret_cast<void*>(a_site.address));
			}
			return false;
		}
		return true;
	}

	void ClearRollback() { RollbackStack().clear(); }

	void PushRollback(SavedSite a_site)
	{
		if (a_site.address && a_site.size) RollbackStack().push_back(a_site);
	}

	bool RollbackAll(LogFn a_log)
	{
		auto& stack = RollbackStack();
		bool  ok = true;
		while (!stack.empty()) {
			if (!RestoreAndVerify(stack.back(), a_log)) ok = false;
			stack.pop_back();
		}
		if (a_log) a_log("PAPYRUS_VM rollback=%s", ok ? "verified" : "FAILED");
		return ok;
	}

	PatchTransaction::PatchTransaction() { ClearRollback(); }

	PatchTransaction::~PatchTransaction()
	{
		if (!_committed) {
			RollbackAll(nullptr);
		}
	}

	void PatchTransaction::Commit()
	{
		_committed = true;
		ClearRollback();
	}
}