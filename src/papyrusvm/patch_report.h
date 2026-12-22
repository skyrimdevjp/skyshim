#pragma once

#include <cstddef>
#include <cstdint>

namespace skyshim::papyrusvm
{
	enum class PatchOutcome : std::uint8_t
	{
		Disabled,
		Skipped,
		Applied,
		Failed,
	};

	struct PatchResult
	{
		const char* name{ nullptr };
		PatchOutcome outcome{ PatchOutcome::Skipped };
		const char* detail{ nullptr };
	};

	using LogFn = void (*)(const char* fmt, ...);

	void LogPatchResult(LogFn a_log, const PatchResult& a_result);
	void RecordPatch(const char* a_name, PatchOutcome a_outcome, const char* a_detail = nullptr);
	void ResetPatchResults();
	const PatchResult* GetPatchResults(std::size_t& a_count);

	bool AnyPatchApplied();
	bool AnyEnabledPatchFailed();
	void MarkAppliedPatchesRolledBack(LogFn a_log);

	void CommitPatchInstallState();
	[[nodiscard]] bool PatchesInstallCommitted();

	bool ShouldSkipExternalPapyrusTweaks();
}