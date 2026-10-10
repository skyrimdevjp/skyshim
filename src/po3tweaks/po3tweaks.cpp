// powerofthree's Tweaks 1.16.0(powerofthree、MIT)の src/main.cpp に当たる入口。SKSE プラグインとしての公開関数(SKSEPlugin_Query、SKSEPlugin_Load)の代わりに、
// Skyshim の実行環境(runtime.cpp、plugins/plugin_host.cpp)から呼ばれる関数にしてある。メッセージごとの処理は元と同じ。
#include "po3tweaks.h"

#include <spdlog/sinks/basic_file_sink.h>

#include "Cache.h"
#include "Compatibility.h"
#include "Experimental.h"
#include "Fixes.h"
#include "Papyrus.h"
#include "Settings.h"
#include "Tweaks.h"

#include "plugins/plugin_host.h"

namespace po3tweaks
{
	namespace
	{
		std::shared_ptr<spdlog::logger>                                g_logger;
		SKSE::Trampoline                                               g_trampoline{ "po3_Tweaks"sv };
		std::vector<bool (*)(RE::BSScript::Internal::VirtualMachine*)> g_papyrus;
	}

	spdlog::logger* Logger() { return g_logger.get(); }

	SKSE::Trampoline& GetTrampoline() { return g_trampoline; }

	void RegisterPapyrus(bool (*a_fn)(RE::BSScript::Internal::VirtualMachine*))
	{
		if (a_fn) g_papyrus.push_back(a_fn);
	}
}

namespace skyshim::po3tweaks
{
	namespace
	{
		LogFn g_log = nullptr;
		bool  g_active = false;

		bool OpenLog(const wchar_t* a_logDir)
		{
			try {
				auto path = std::filesystem::path(a_logDir ? a_logDir : L".");
				path /= Version::PROJECT;
				path += ".log"sv;
				auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);

				// spdlog の既定のロガーは、取り込んだ Engine Fixes が使うので、名前付きの別のロガーにする(書式は元と同じ)。
				auto log = std::make_shared<spdlog::logger>("po3_Tweaks"s, std::move(sink));
				log->set_level(spdlog::level::info);
				log->flush_on(spdlog::level::info);
				log->set_pattern("[%H:%M:%S:%e] %v"s);
				::po3tweaks::g_logger = std::move(log);
				return true;
			} catch (...) {
				return false;  // ログが開けなくても、修正は入れる
			}
		}

		// 元の MessageHandler と同じ処理。元と違い、例外はここで止める(ゲームの割り込みの中から呼ばれるため。設定ファイルの数値が読めないときなど)。
		void MessageHandler(skyshim::plugins::Message a_type)
		{
			try {
				switch (a_type) {
				case skyshim::plugins::kPostLoad:
					{
						logger::info("{:*^50}", "POST LOAD PATCH"sv);

						Settings::GetSingleton()->Load();

						Fixes::PostLoad::Install();
						Tweaks::PostLoad::Install();

						Experimental::Install();
					}
					break;
				case skyshim::plugins::kPostPostLoad:
					{
						logger::info("{:*^50}", "PLUGIN COMPATIBILITY CHECK"sv);

						Compatibility::DoCheck();

						logger::info("{:*^50}", "POST POST LOAD PATCH"sv);

						Fixes::PostPostLoad::Install();
					}
					break;
				case skyshim::plugins::kDataLoaded:
					{
						logger::info("{:*^50}", "DATA LOADED PATCH"sv);

						Fixes::DataLoaded::Install();
						Tweaks::DataLoaded::Install();
					}
					break;
				default:
					break;
				}
			} catch (const std::exception& e) {
				logger::critical("exception: {}"sv, e.what());
				if (g_log) g_log("PO3_TWEAKS exception during message %u: %s", static_cast<unsigned>(a_type), e.what());
			} catch (...) {
				logger::critical("unknown exception"sv);
				if (g_log) g_log("PO3_TWEAKS exception during message %u", static_cast<unsigned>(a_type));
			}
		}

		// 元が SKSE の Papyrus のインターフェイスに登録する関数(Papyrus::Bind と、Experimental の ScriptSpeedup)を、VM ができたときに呼ぶ。
		bool PapyrusAdapter(RE::BSScript::IVirtualMachine* a_vm)
		{
			auto* vm = static_cast<RE::BSScript::Internal::VirtualMachine*>(a_vm);
			bool  ok = true;
			for (const auto fn : ::po3tweaks::g_papyrus) ok = fn(vm) && ok;
			return ok;
		}
	}

	bool Install(LogFn a_log, const wchar_t* a_logDir)
	{
		if (g_active) return true;
		g_log = a_log;

		const auto ver = REL::Module::get().version();
		if (ver != SKSE::RUNTIME_SSE_1_5_97) {
			if (a_log) a_log("PO3_TWEAKS=off (built-in powerofthree's Tweaks supports 1.5.97 only; runtime %s)", ver.string().c_str());
			return false;
		}

		const bool logOpen = OpenLog(a_logDir);
		logger::info("{} v{} (built into Skyshim)"sv, Version::PROJECT, Version::NAME);
		logger::info("Game version : {}", ver.string());

		::po3tweaks::g_trampoline.create(450);  // max trampoline space need + an extra thunk_call

		::po3tweaks::RegisterPapyrus(Papyrus::Bind);
		skyshim::plugins::AddInternalPapyrus(&PapyrusAdapter);
		skyshim::plugins::AddInternalListener(&MessageHandler);

		g_active = true;
		if (a_log) a_log("PO3_TWEAKS=PASS (built-in powerofthree's Tweaks %s; settings=Data/SKSE/Plugins/po3_Tweaks.ini; log=%s)", std::string(Version::NAME).c_str(), logOpen ? "po3_Tweaks.log" : "none");
		return true;
	}

	bool Active() { return g_active; }
}
