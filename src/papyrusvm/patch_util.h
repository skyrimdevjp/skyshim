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
		std::uintptr_t                            address{ 0 };
		std::array<std::uint8_t, kMaxPatchSpan> bytes{};
		std::size_t                               size{ 0 };
		std::uint32_t                             page_protect_raw{ 0 };
		bool                                      page_protect_valid{ false };

		[[nodiscard]] bool ValidForRollback() const
		{
			return address != 0 && size != 0 && page_protect_valid;
		}
	};

	bool SupportedRuntime(LogFn a_log);

	bool AddressInExecutableModule(std::uintptr_t a_address, std::size_t a_length, LogFn a_log);
	bool AddressInExecutableMemory(std::uintptr_t a_address, std::size_t a_length, LogFn a_log);
	bool ValidateBranchTarget(std::uintptr_t a_target, LogFn a_log, const char* a_label);
	bool BytesMatch(std::uintptr_t a_site, std::span<const std::uint8_t> a_expected);
	bool SiteLooksPatched(std::uintptr_t a_site, std::size_t a_len);

	bool ValidateVanillaOrAbort(LogFn a_log, const char* a_label, std::uintptr_t a_site, std::span<const std::uint8_t> a_expected);
	bool RevalidateVanillaBeforeWrite(LogFn a_log, const char* a_label, std::uintptr_t a_site, std::span<const std::uint8_t> a_expected);

	SavedSite Save(std::uintptr_t a_site, std::size_t a_size);
	bool      RestoreAndVerify(const SavedSite& a_site, LogFn a_log);

	bool WriteBytes(LogFn a_log, const char* a_label, std::uintptr_t a_site, std::span<const std::uint8_t> a_bytes);
	bool WriteTrampolineBytes(LogFn a_log, const char* a_label, std::uintptr_t a_site, std::span<const std::uint8_t> a_bytes);

	void ReserveRollback(std::size_t a_slots);
	void ClearRollback();
	void PushRollback(SavedSite a_site);
	[[nodiscard]] bool RollbackAll(LogFn a_log);
	[[nodiscard]] bool UnrecoverableRollback();
	[[nodiscard]] bool HadPatchInstallFailure();

	class PatchTransaction final
	{
	public:
		PatchTransaction();
		~PatchTransaction();

		PatchTransaction(const PatchTransaction&) = delete;
		PatchTransaction& operator=(const PatchTransaction&) = delete;

		[[nodiscard]] bool Rollback(LogFn a_log);
		void               Commit();

		[[nodiscard]] bool committed() const { return _committed; }

	private:
		bool _committed{ false };
		bool _rolledBack{ false };
	};
}