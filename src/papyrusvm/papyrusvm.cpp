#include "RE/Skyrim.h"
#include "SKSE/Trampoline.h"

#include "install.h"
#include "papyrusvm.h"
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
		Settings::Get().Load();

		g_trampoline.create(512);

		int ok = 0;
		if (InstallMaxOps(a_log)) ++ok;
		if (InstallStackDumpTimeout(a_log)) ++ok;
		if (InstallToggleScriptFix(a_log)) ++ok;
		if (InstallRecursionFix(a_log)) ++ok;

		g_active = ok > 0;
		if (a_log) {
			a_log("PAPYRUS_VM=%s (%d patches; settings=Data/SKSE/Plugins/SkyshimPapyrus.ini)",
				g_active ? "PASS" : "WARN(no patches applied)",
				ok);
		}
		if (g_fileLog) {
			g_fileLog->info("installed {} patches", ok);
		}
		return g_active;
	}
}