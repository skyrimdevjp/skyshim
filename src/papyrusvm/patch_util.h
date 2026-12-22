#pragma once

#include "papyrusvm.h"

#include "REL/Relocation.h"
#include "SKSE/Version.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace skyshim::papyrusvm::patchutil
{
	inline constexpr std::size_t kMaxPatchSpan = 32;

	struct SavedSite
	{
		std::uintptr_t               address{ 0 };
		std::array<std::uint8_t, kMaxPatchSpan> bytes{};
		std::size_t                  size{ 0 };
	};

	bool SupportedRuntime(LogFn a_log);

	bool AddressInExecutableModule(std::uintptr_t a_address, std::size_t a_length, LogFn a_log);
	bool BytesMatch(std::uintptr_t a_site, std::span<const std::uint8_t> a_expected);
	bool SiteLooksPatched(std::uintptr_t a_site, std::size_t a_len);

	bool ValidateVanillaOrAbort(LogFn a_log, const char* a_label, std::uintptr_t a_site, std::span<const std::uint8_t> a_expected);

	SavedSite Save(std::uintptr_t a_site, std::size_t a_size);
	bool      RestoreAndVerify(const SavedSite& a_site, LogFn a_log);

	void ClearRollback();
	void PushRollback(SavedSite a_site);
	bool RollbackAll(LogFn a_log);

	class PatchTransaction final
	{
	public:
		PatchTransaction();
		~PatchTransaction();

		PatchTransaction(const PatchTransaction&) = delete;
		PatchTransaction& operator=(const PatchTransaction&) = delete;

		void Commit();
		[[nodiscard]] bool committed() const { return _committed; }

	private:
		bool _committed{ false };
	};
}