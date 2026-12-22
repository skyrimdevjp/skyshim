#include "patch_report.h"

#include <array>

namespace skyshim::papyrusvm
{
	namespace
	{
		std::array<PatchResult, 4> g_results{};
		std::size_t                g_count{ 0 };
		bool                       g_installCommitted{ false };
		bool                       g_snapshotSkipExternal{ false };

		void Push(const char* a_name, PatchOutcome a_outcome, const char* a_detail)
		{
			if (g_count >= g_results.size()) return;
			g_results[g_count++] = PatchResult{ a_name, a_outcome, a_detail };
		}
	}

	void ResetPatchResults()
	{
		g_count = 0;
		g_installCommitted = false;
		g_snapshotSkipExternal = false;
	}

	const PatchResult* GetPatchResults(std::size_t& a_count)
	{
		a_count = g_count;
		return g_results.data();
	}

	void LogPatchResult(LogFn a_log, const PatchResult& a_result)
	{
		if (!a_log || !a_result.name) return;
		const char* tag = "UNKNOWN";
		switch (a_result.outcome) {
		case PatchOutcome::Disabled: tag = "DISABLED"; break;
		case PatchOutcome::Skipped: tag = "SKIPPED"; break;
		case PatchOutcome::Applied: tag = "APPLIED"; break;
		case PatchOutcome::Failed: tag = "FAILED"; break;
		}
		if (a_result.detail) {
			a_log("PAPYRUS_VM patch %s=%s (%s)", a_result.name, tag, a_result.detail);
		} else {
			a_log("PAPYRUS_VM patch %s=%s", a_result.name, tag);
		}
	}

	void RecordPatch(const char* a_name, PatchOutcome a_outcome, const char* a_detail)
	{
		Push(a_name, a_outcome, a_detail);
	}

	bool AnyPatchApplied()
	{
		for (std::size_t i = 0; i < g_count; ++i) {
			if (g_results[i].outcome == PatchOutcome::Applied) return true;
		}
		return false;
	}

	bool AnyEnabledPatchFailed()
	{
		for (std::size_t i = 0; i < g_count; ++i) {
			if (g_results[i].outcome == PatchOutcome::Failed) return true;
		}
		return false;
	}

	void CommitPatchInstallState()
	{
		g_snapshotSkipExternal = AnyPatchApplied() && !AnyEnabledPatchFailed();
		g_installCommitted = true;
	}

	bool PatchesInstallCommitted() { return g_installCommitted; }

	void MarkAppliedPatchesRolledBack(LogFn a_log)
	{
		if (g_installCommitted) {
			if (a_log) a_log("PAPYRUS_VM patch outcomes: rollback report skipped (already committed)");
			return;
		}
		for (std::size_t i = 0; i < g_count; ++i) {
			if (g_results[i].outcome == PatchOutcome::Applied) {
				g_results[i].outcome = PatchOutcome::Failed;
				g_results[i].detail = "rolled back";
			}
		}
		if (a_log) a_log("PAPYRUS_VM patch outcomes: rolled back APPLIED entries");
	}

	bool ShouldSkipExternalPapyrusTweaks()
	{
		if (g_installCommitted) {
			return g_snapshotSkipExternal;
		}
		return AnyPatchApplied() && !AnyEnabledPatchFailed();
	}
}