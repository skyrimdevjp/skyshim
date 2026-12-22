#include "install_post_commit.h"

namespace skyshim::papyrusvm
{
	namespace
	{
		bool g_forceFileLogFail{ false };
	}

	namespace test
	{
		void SetForceFileLogFail(bool a_value) { g_forceFileLogFail = a_value; }
	}

	bool ComputeActiveFromResults(std::size_t a_count, const PatchResult* a_results)
	{
		if (!a_results) return false;
		bool applied = false;
		bool failed = false;
		for (std::size_t i = 0; i < a_count; ++i) {
			if (a_results[i].outcome == PatchOutcome::Applied) applied = true;
			if (a_results[i].outcome == PatchOutcome::Failed) failed = true;
		}
		return applied && !failed;
	}

	bool ComputeSkipExternalFromResults(std::size_t a_count, const PatchResult* a_results)
	{
		return ComputeActiveFromResults(a_count, a_results);
	}

	bool OpenFileLogWithOptions(const wchar_t* /*a_logDir*/, const PostCommitLogOptions& a_opts)
	{
		return PostCommitFileLogWouldSucceed(a_opts);
	}

	bool PostCommitFileLogWouldSucceed(const PostCommitLogOptions& a_opts)
	{
		return !(a_opts.force_file_log_fail || g_forceFileLogFail);
	}

	void RunPostCommitLogging(LogFn a_log, const wchar_t* a_logDir, const PostCommitLogOptions& a_opts)
	{
		std::size_t count = 0;
		const auto* results = GetPatchResults(count);
		for (std::size_t i = 0; i < count; ++i) {
			LogPatchResult(a_log, results[i]);
		}
		if (!OpenFileLogWithOptions(a_logDir, a_opts) && a_log) {
			a_log("PAPYRUS_VM=WARN (SkyshimPapyrus.log unavailable; committed patch state unchanged)");
		}
	}
}