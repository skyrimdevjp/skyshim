#include "RE/Skyrim.h"
#include "SKSE/Trampoline.h"

#include "install.h"
#include "install_post_commit.h"
#include "max_ops_codegen.h"
#include "papyrusvm.h"
#include "stack_dump_codegen.h"
#include "patch_report.h"
#include "patch_util.h"
#include "settings.h"

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/spdlog.h>

#include <filesystem>

namespace skyshim::papyrusvm
{
	namespace
	{
		LogFn                           g_log{ nullptr };
		bool                            g_active{ false };
		std::shared_ptr<spdlog::logger> g_fileLog;

		SKSE::Trampoline g_trampoline{ std::string_view{ "SkyshimPapyrusVM" } };

		bool OpenSkyshimPapyrusFileLog(const wchar_t* a_logDir)
		{
			try {
				auto path = std::filesystem::path(a_logDir ? a_logDir : L".");
				path /= L"SkyshimPapyrus.log";
				auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
				g_fileLog = std::make_shared<spdlog::logger>("SkyshimPapyrus", std::move(sink));
				g_fileLog->set_level(spdlog::level::info);
				g_fileLog->flush_on(spdlog::level::info);
				return true;
			} catch (...) {
				return false;
			}
		}

		void LogSummaryToFile(LogFn a_log)
		{
			std::size_t count = 0;
			const auto* results = GetPatchResults(count);
			for (std::size_t i = 0; i < count; ++i) {
				LogPatchResult(a_log, results[i]);
				if (g_fileLog && results[i].name) {
					g_fileLog->info("patch {} outcome {}", results[i].name, static_cast<int>(results[i].outcome));
				}
			}
		}

		using Runner = bool (*)(LogFn, PatchPhase);

		bool RunAll(LogFn a_log, PatchPhase a_phase)
		{
			const Runner runners[] = {
				RunMaxOps,
				RunStackDumpTimeout,
				RunToggleScriptFix,
				RunRecursionFix,
			};
			for (auto* fn : runners) {
				if (!fn(a_log, a_phase)) {
					return false;
				}
			}
			return true;
		}

		bool ExternalPapyrusTweaksDllExists()
		{
			std::error_code ec;
			return std::filesystem::exists(L"Data/SKSE/Plugins/PapyrusTweaks.dll", ec);
		}

		bool BuiltinPatchesWouldApply()
		{
			const auto& s = Settings::Get();
			if (maxops_codegen::ShouldApplyPatch(s.maxOpsPerFrame)) return true;
			if (stackdump_codegen::ShouldApplyPatch(s.stackDumpTimeoutMs)) return true;
			return false;
		}
	}

	SKSE::Trampoline& Trampoline()
	{
		return g_trampoline;
	}

	bool Active() { return g_active; }

	bool UnrecoverablePatchState() { return patchutil::UnrecoverableRollback(); }

	void HaltIfUnrecoverablePatchState(LogFn a_log)
	{
		if (!patchutil::UnrecoverableRollback()) {
			return;
		}
		if (a_log) {
			a_log("STOP: PAPYRUS_VM unrecoverable patch rollback — terminating process");
		}
		if (TerminateProcess(GetCurrentProcess(), 1) == FALSE) {
			ExitProcess(1);
		}
		for (;;) {
			Sleep(1000);
		}
	}

	bool Install(LogFn a_log, const wchar_t* a_logDir)
	{
		g_log = a_log;
		ResetPatchResults();
		patchutil::ClearRollback();
		g_active = false;

		Settings::Get().Load(a_log);

		if (!patchutil::SupportedRuntime(a_log)) {
			if (a_log) a_log("PAPYRUS_VM=FAIL (unsupported runtime)");
			return false;
		}

		const auto& settings = Settings::Get();
		if (settings.preferExternalPapyrusTweaks && ExternalPapyrusTweaksDllExists()) {
			if (a_log) {
				a_log("PAPYRUS_VM=SKIP builtin (bPreferExternalPapyrusTweaks=true; PapyrusTweaks.dll present)");
				a_log("PAPYRUS_VM note: external DLL owns VM tweaks; builtin max_ops/stack_dump not applied");
			}
			RecordPatch("max_ops", PatchOutcome::Skipped, "external preferred");
			RecordPatch("stack_dump_timeout", PatchOutcome::Skipped, "external preferred");
			RecordPatch("toggle_scripts", PatchOutcome::Disabled, "unverified");
			RecordPatch("recursion", PatchOutcome::Disabled, "unverified");
			LogSummaryToFile(a_log);
			return true;
		}

		if (settings.preferExternalPapyrusTweaks && !ExternalPapyrusTweaksDllExists()) {
			if (a_log) a_log("PAPYRUS_VM=WARN (bPreferExternalPapyrusTweaks=true but PapyrusTweaks.dll missing; using builtin)");
		}

		if (!BuiltinPatchesWouldApply()) {
			if (a_log) a_log("PAPYRUS_VM=WARN (all verified builtin patches disabled; external PapyrusTweaks.dll not blocked)");
		} else if (ExternalPapyrusTweaksDllExists() && a_log) {
			a_log("PAPYRUS_VM note: builtin preferred; overlapping patches will skip external PapyrusTweaks.dll (not a full replacement)");
		}

		bool committed = false;
		patchutil::PatchTransaction tx;
		try {
			if (!RunAll(a_log, PatchPhase::Validate)) {
				if (a_log) a_log("PAPYRUS_VM=FAIL (validation failed; no bytes written)");
				return false;
			}

			patchutil::ReserveRollback(2);
			if (MaxOpsNeedsTrampoline()) {
				g_trampoline.create(512);
			}

			if (!RunAll(a_log, PatchPhase::Prepare)) {
				if (a_log) a_log("PAPYRUS_VM=FAIL (prepare failed; no bytes written)");
				return false;
			}
			if (!RunAll(a_log, PatchPhase::Apply)) {
				MarkAppliedPatchesRolledBack(a_log);
				if (!tx.Rollback(a_log)) {
					if (a_log) a_log("PAPYRUS_VM=ABORT (apply failed; rollback unrecoverable)");
					return false;
				}
				if (a_log) a_log("PAPYRUS_VM=FAIL (apply failed; rolled back)");
				return false;
			}
			if (!RunAll(a_log, PatchPhase::Verify)) {
				MarkAppliedPatchesRolledBack(a_log);
				if (!tx.Rollback(a_log)) {
					if (a_log) a_log("PAPYRUS_VM=ABORT (verify failed; rollback unrecoverable)");
					return false;
				}
				if (a_log) a_log("PAPYRUS_VM=FAIL (verify failed; rolled back)");
				return false;
			}
			tx.Commit();
			CommitPatchInstallState();
			std::size_t resultCount = 0;
			const auto* results = GetPatchResults(resultCount);
			g_active = ComputeActiveFromResults(resultCount, results);
			committed = true;
		} catch (...) {
			if (!PatchesInstallCommitted()) {
				MarkAppliedPatchesRolledBack(a_log);
			}
			if (!tx.Rollback(a_log) && a_log) {
				a_log("PAPYRUS_VM=ABORT (exception; rollback unrecoverable)");
			} else if (a_log) {
				a_log("PAPYRUS_VM=FAIL (exception during install)");
			}
			return false;
		}

		if (committed) {
			const PostCommitLogOptions logOpts{};
			bool                       fileLogOk = false;
			if (PostCommitFileLogWouldSucceed(logOpts)) {
				fileLogOk = OpenSkyshimPapyrusFileLog(a_logDir);
				if (!fileLogOk && a_log) {
					a_log("PAPYRUS_VM=WARN (SkyshimPapyrus.log create failed; committed patch state unchanged)");
				}
			} else if (a_log) {
				a_log("PAPYRUS_VM=WARN (SkyshimPapyrus.log skipped by policy; committed patch state unchanged)");
			}
			LogSummaryToFile(a_log);

			if (a_log) {
				if (g_active) {
					a_log("PAPYRUS_VM=PASS (patches applied; subset of PapyrusTweaks; settings=Data/SKSE/Plugins/SkyshimPapyrus.ini)");
				} else if (AnyEnabledPatchFailed()) {
					a_log("PAPYRUS_VM=FAIL (one or more patches failed)");
				} else {
					a_log("PAPYRUS_VM=WARN (no patches applied; all disabled or skipped)");
				}
			}
		}

		return !UnrecoverablePatchState();
	}
}