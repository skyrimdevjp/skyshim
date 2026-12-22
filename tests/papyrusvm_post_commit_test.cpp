#include "papyrusvm/install_post_commit.h"
#include "papyrusvm/patch_report.h"

#include <cstdio>
#include <cstdlib>

namespace
{
	int g_failures = 0;

	void Check(bool a_ok, const char* a_msg)
	{
		if (!a_ok) {
			std::fprintf(stderr, "FAIL: %s\n", a_msg);
			++g_failures;
		}
	}
}

int main()
{
	using namespace skyshim::papyrusvm;

	ResetPatchResults();
	RecordPatch("max_ops", PatchOutcome::Applied, "cave27+rel32");
	RecordPatch("stack_dump_timeout", PatchOutcome::Applied, nullptr);
	CommitPatchInstallState();

	std::size_t count = 0;
	const auto* results = GetPatchResults(count);
	Check(ComputeActiveFromResults(count, results), "active after commit");
	Check(ComputeSkipExternalFromResults(count, results), "skip external after commit");
	Check(ShouldSkipExternalPapyrusTweaks(), "ShouldSkipExternal snapshot");

	MarkAppliedPatchesRolledBack(nullptr);
	Check(GetPatchResults(count)[0].outcome == PatchOutcome::Applied, "committed rollback report skipped");
	Check(ShouldSkipExternalPapyrusTweaks(), "skip external after bogus rollback mark");

	PostCommitLogOptions fail{};
	fail.force_file_log_fail = true;
	Check(!PostCommitFileLogWouldSucceed(fail), "simulated file log fail");
	Check(ShouldSkipExternalPapyrusTweaks(), "skip external after simulated log fail");
	Check(ComputeActiveFromResults(count, results), "active unchanged after log fail");

	if (g_failures == 0) {
		std::printf("papyrusvm_post_commit_test: PASS\n");
		return EXIT_SUCCESS;
	}
	std::printf("papyrusvm_post_commit_test: FAIL (%d)\n", g_failures);
	return EXIT_FAILURE;
}