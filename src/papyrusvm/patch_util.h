#pragma once

#include "papyrusvm.h"
#include "patch_report.h"

#include "REL/Relocation.h"
#include "SKSE/Version.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace skyshim::papyrusvm::patchutil
{
	struct SavedSite
	{
		std::uintptr_t address{ 0 };
		std::array<std::uint8_t, 32> bytes{};
		std::size_t                    size{ 0 };
	};

	inline bool SupportedRuntime(LogFn a_log)
	{
		const auto ver = REL::Module::get().version();
#if defined(SKYRIM_SUPPORT_AE)
		if (REL::Module::IsAE()) {
			if (ver != REL::Version{ 1, 7, 104, 0 }) {
				if (a_log) a_log("PAPYRUS_VM runtime=FAIL (AE build supports 1.7.104 only; got %s)", ver.string().c_str());
				return false;
			}
			return true;
		}
#endif
		if (ver != SKSE::RUNTIME_SSE_1_5_97) {
			if (a_log) a_log("PAPYRUS_VM runtime=FAIL (SE build supports 1.5.97 only; got %s)", ver.string().c_str());
			return false;
		}
		return true;
	}

	inline bool BytesMatch(std::uintptr_t a_site, std::span<const std::uint8_t> a_expected)
	{
		if (a_expected.empty()) return false;
		return std::memcmp(reinterpret_cast<const void*>(a_site), a_expected.data(), a_expected.size()) == 0;
	}

	inline bool SiteLooksPatched(std::uintptr_t a_site, std::size_t a_len)
	{
		const auto* p = reinterpret_cast<const std::uint8_t*>(a_site);
		if (!p || a_len == 0) return true;
		if (p[0] == 0xE9 || p[0] == 0xEB) return true;
		for (std::size_t i = 0; i < a_len; ++i) {
			if (p[i] != 0x90) return false;
		}
		return a_len >= 5;
	}

	inline bool ValidateVanillaOrAbort(LogFn a_log, const char* a_label, std::uintptr_t a_site, std::span<const std::uint8_t> a_expected)
	{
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

	inline SavedSite Save(std::uintptr_t a_site, std::size_t a_size)
	{
		SavedSite s{};
		s.address = a_site;
		s.size = a_size;
		std::memcpy(s.bytes.data(), reinterpret_cast<const void*>(a_site), a_size);
		return s;
	}

	inline void Restore(const SavedSite& a_site)
	{
		if (a_site.address && a_site.size) {
			REL::safe_write(a_site.address, a_site.bytes.data(), a_site.size);
		}
	}

	inline std::vector<SavedSite>& RollbackStack()
	{
		static std::vector<SavedSite> stack;
		return stack;
	}

	inline void ClearRollback()
	{
		RollbackStack().clear();
	}

	inline void PushRollback(SavedSite a_site)
	{
		RollbackStack().push_back(a_site);
	}

	inline void RollbackAll(LogFn a_log)
	{
		auto& stack = RollbackStack();
		while (!stack.empty()) {
			Restore(stack.back());
			stack.pop_back();
		}
		if (a_log) a_log("PAPYRUS_VM rollback=done");
	}
}