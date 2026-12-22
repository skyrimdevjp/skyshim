#pragma once

#include "patch_report.h"

namespace skyshim::papyrusvm
{
	struct PostCommitLogOptions
	{
		bool force_file_log_fail{ false };
	};

	[[nodiscard]] bool ComputeActiveFromResults(std::size_t a_count, const PatchResult* a_results);
	[[nodiscard]] bool ComputeSkipExternalFromResults(std::size_t a_count, const PatchResult* a_results);

	[[nodiscard]] bool PostCommitFileLogWouldSucceed(const PostCommitLogOptions& a_opts);
	bool               OpenFileLogWithOptions(const wchar_t* a_logDir, const PostCommitLogOptions& a_opts);

	void RunPostCommitLogging(LogFn a_log, const wchar_t* a_logDir, const PostCommitLogOptions& a_opts);

	namespace test
	{
		void SetForceFileLogFail(bool a_value);
	}
}