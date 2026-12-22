#include "RE/Skyrim.h"
#include "SKSE/Trampoline.h"

#include "install.h"
#include "papyrusvm.h"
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
		LogFn                     g_log{ nullptr };
		bool                      g_active{ false };
		std::shared_ptr<spdlog::logger> g_fileLog;

		SKSE::Trampoline g_trampoline{ std::string_view{ "SkyshimPapyrusVM" } };

		bool OpenFileLog(const wchar_t* a_logDir)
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

		void LogSummary(LogFn a_log)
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
	}

	SKSE::Trampoline& Trampoline()
	{
		return g_trampoline;
	}

	bool Active() { return g_active; }

	bool Install(LogFn a_log, const wchar_t* a_logDir)
	{
		g_log = a_log;
		OpenFileLog(a_logDir);
		ResetPatchResults();
		patchutil::ClearRollback();
		g_active = false;

		Settings::Get().Load(a_log);

		if (!patchutil::SupportedRuntime(a_log)) {
			if (a_log) a_log("PAPYRUS_VM=FAIL (unsupported runtime)");
			return false;
		}

		g_trampoline.create(512);

		try {
			if (!RunAll(a_log, PatchPhase::Validate)) {
				LogSummary(a_log);
				if (a_log) a_log("PAPYRUS_VM=FAIL (pre-install validation failed; no bytes written)");
				return false;
			}

			patchutil::PatchTransaction tx;
			if (!RunAll(a_log, PatchPhase::Apply)) {
				MarkAppliedPatchesRolledBack(a_log);
				if (!patchutil::RollbackAll(a_log)) {
					if (a_log) a_log("PAPYRUS_VM=ABORT (rollback verify failed; treat patches as inactive)");
					LogSummary(a_log);
					return false;
				}
				LogSummary(a_log);
				if (a_log) a_log("PAPYRUS_VM=FAIL (apply failed; rolled back)");
				return false;
			}
			tx.Commit();
		} catch (...) {
			MarkAppliedPatchesRolledBack(a_log);
			if (!patchutil::RollbackAll(a_log) && a_log) {
				a_log("PAPYRUS_VM=ABORT (exception and rollback verify failed)");
			}
			LogSummary(a_log);
			if (a_log) a_log("PAPYRUS_VM=FAIL (exception during install)");
			return false;
		}

		LogSummary(a_log);
		g_active = AnyPatchApplied() && !AnyEnabledPatchFailed();

		if (a_log) {
			if (g_active) {
				a_log("PAPYRUS_VM=PASS (patches applied; subset of PapyrusTweaks; settings=Data/SKSE/Plugins/SkyshimPapyrus.ini)");
			} else if (AnyEnabledPatchFailed()) {
				a_log("PAPYRUS_VM=FAIL (one or more patches failed)");
			} else {
				a_log("PAPYRUS_VM=WARN (no patches applied; all disabled or skipped)");
			}
		}
		return g_active;
	}
}