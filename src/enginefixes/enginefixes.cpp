// SSE Engine Fixes 7.0.20(aers、MIT)の src/main.cpp に当たる入口。SKSE プラグインとしての公開関数(Initialize、SKSEPlugin_Load)の代わりに、
// Skyshim の実行環境(runtime.cpp、plugins/plugin_host.cpp)から呼ばれる関数にしてある。処理の順は元と同じ。
#include "enginefixes.h"

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/msvc_sink.h>
#include <spdlog/spdlog.h>

#include "clean_cosaves.h"
#include "fixes/bslightingshader_parallax_bug.h"
#include "fixes/fixes.h"
#include "fixes/save_screenshots.h"
#include "fixes/tree_reflections.h"
#include "memory/allocator.h"
#include "memory/memory.h"
#include "patches/patches.h"
#include "patches/save_added_sound_categories.h"
#include "settings.h"
#include "warnings/warnings.h"

// Skyshim: CommonLib 本体は Xbyak なしでビルドしている(CMakeLists.txt)。このライブラリだけが SKSE_SUPPORT_XBYAK を定義していて、
// Xbyak のコードを中継メモリに置く関数の本体を、ここで持つ(CommonLib の src/SKSE/Trampoline.cpp の、同じ関数と同じ内容)。
void* SKSE::Trampoline::allocate(Xbyak::CodeGenerator& a_code)
{
	auto result = do_allocate(a_code.getSize());
	log_stats();
	std::memcpy(result, a_code.getCode(), a_code.getSize());
	return result;
}

namespace skyshim::enginefixes
{
	namespace
	{
		bool g_isPreloaded = false;

		std::chrono::high_resolution_clock::time_point start;

#ifdef SKYRIM_AE
		// 1.7.104 では入れない修正(設定ファイルで有効でも止める)。
		// 書き換え先の命令は 1.7.104 の実行ファイルで確かめてあるが、これらは C++ の側で CommonLibSSE-NG の構造体(Actor、PlayerCharacter、
		// TESDataHandler、TESFile など)のメンバーを読む。その配置は AE の古い版のもので、1.7.104 と合わないものがある
		// (例: PlayerCharacter の追加パークの配列。1.7.104 のゲーム自身のコードは +0x4C0 を使うが、CommonLib の配置はそこを指さず、DoublePerkApply がロードのあとで落ちた)。
		// 配置を 1.7.104 で確かめたものから、この一覧から外す(docs/BUILD.md の 10.13)。環境変数 SKYSHIM_ENGINE_FIXES_UNVERIFIED を設定すると、止めない(調査用)。
		std::string HoldBackUnverified()
		{
			if (std::getenv("SKYSHIM_ENGINE_FIXES_UNVERIFIED")) return {};
			struct Held
			{
				Settings::Bool* setting;
				const char*     name;
			};
			const Held list[] = {
				{ &Settings::Fixes::bArcheryDownwardAiming, "ArcheryDownwardAiming" },
				{ &Settings::Fixes::bBGSKeywordFormLoadCrash, "BGSKeywordFormLoadCrash" },
				{ &Settings::Fixes::bBSLightingShaderForceAlphaTest, "BSLightingShaderForceAlphaTest" },
				{ &Settings::Fixes::bBSLightingShaderPropertyShadowMap, "BSLightingShaderPropertyShadowMap" },
				{ &Settings::Fixes::bCalendarSkipping, "CalendarSkipping" },
				{ &Settings::Fixes::bCellInit, "CellInit" },
				{ &Settings::Fixes::bClimateLoad, "ClimateLoad" },
				{ &Settings::Fixes::bConjurationEnchantAbsorbs, "ConjurationEnchantAbsorbs" },
				{ &Settings::Fixes::bDoublePerkApply, "DoublePerkApply" },
				{ &Settings::Fixes::bESLCELLLoadBug, "ESLCELLLoadBug" },
				{ &Settings::Fixes::bGetKeywordItemCount, "GetKeywordItemCount" },
				{ &Settings::Fixes::bMusicOverlap, "MusicOverlap" },
				{ &Settings::Fixes::bNiControllerNoTarget, "NiControllerNoTarget" },
				{ &Settings::Fixes::bNullProcessCrash, "NullProcessCrash" },
				{ &Settings::Fixes::bPerkFragmentIsRunning, "PerkFragmentIsRunning" },
				{ &Settings::Fixes::bPrecomputedPaths, "PrecomputedPaths" },
				{ &Settings::Fixes::bRemovedSpellBook, "RemovedSpellBook" },
				{ &Settings::Fixes::bSavedHavokDataLoadInit, "SavedHavokDataLoadInit" },
				{ &Settings::Fixes::bTextureLoadCrash, "TextureLoadCrash" },
				{ &Settings::Fixes::bTorchLandscape, "TorchLandscape" },
				{ &Settings::Fixes::bWeaponBlockScaling, "WeaponBlockScaling" },
				{ &Settings::Patches::bDisableSnowFlag, "DisableSnowFlag" },
				{ &Settings::Patches::bFormCaching, "FormCaching" },
				{ &Settings::Patches::bSaveAddedSoundCategories, "SaveAddedSoundCategories" },
				{ &Settings::Patches::bTreeLodReferenceCaching, "TreeLodReferenceCaching" },
				{ &Settings::Warnings::bRefHandleLimit, "RefHandleLimit (warning)" },
				// 描画パス(BSRenderPass)を自前で確保・初期化する。1.7.104 の Riverwood で、描画の中で図形をシェーダーとして呼んで落ちた(問題 47)。
				{ &Settings::MemoryManager::bOverrideRenderPassCache, "RenderPassCache (memory)" },
			};
			std::string names;
			for (const auto& held : list) {
				if (!held.setting->GetValue()) continue;
				held.setting->SetValue(false);
				if (!names.empty()) names += ", ";
				names += held.name;
			}
			return names;
		}
#endif

		bool OpenLog(const wchar_t* a_logDir)
		{
			try {
				auto path = std::filesystem::path(a_logDir ? a_logDir : L".");
				path /= "EngineFixes.log";

				std::vector<spdlog::sink_ptr> sinks{
					std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true),
					std::make_shared<spdlog::sinks::msvc_sink_mt>()
				};

				auto logger = std::make_shared<spdlog::logger>("global", sinks.begin(), sinks.end());
				logger->set_level(spdlog::level::info);
				logger->flush_on(spdlog::level::info);

				spdlog::set_default_logger(std::move(logger));
				spdlog::set_pattern("[%Y-%m-%d %T.%e][%-16s:%-4#][%L]: %v");
				return true;
			} catch (...) {
				return false;  // ログが開けなくても、修正は入れる
			}
		}
	}

	bool Preload(LogFn a_log, const wchar_t* a_logDir)
	{
		if (g_isPreloaded) return true;

		start = std::chrono::high_resolution_clock::now();
		const bool logOpen = OpenLog(a_logDir);

		logger::info("EngineFixes v{}.{}.{} PreLoad (built into Skyshim)"sv, Version::MAJOR, Version::MINOR, Version::PATCH);

		// SE 用のビルドは 1.5.97、AE 用のビルドは 1.7.104 のオフセットだけを持っている(ほかの版では入れない)。
		const auto ver = REL::Module::get().version();
		if (ver != VAR_NUM(SKSE::RUNTIME_SSE_1_5_97, REL::Version(1, 7, 104, 0))) {
			logger::error("Unsupported runtime version {}"sv, ver.string());
			if (a_log) a_log("ENGINE_FIXES=off (built-in Engine Fixes supports %s only)", VAR_NUM("1.5.97", "1.7.104"));
			return false;
		}

		auto& trampoline = SKSE::GetTrampoline();
		trampoline.create(1 << 11);

		const int files = Settings::Load();

		if (Settings::General::bVerboseLogging.GetValue()) {
			spdlog::set_level(spdlog::level::trace);
			spdlog::flush_on(spdlog::level::trace);

			logger::trace("enabled verbose logging"sv);
		}
		logger::info("settings: {} file(s) read (Data/SKSE/Plugins/EngineFixes.toml, EngineFixesCustom.toml)"sv, files);

#ifdef SKYRIM_AE
		const std::string held = HoldBackUnverified();
		if (!held.empty()) {
			logger::warn("held back on 1.7.104 (they use CommonLibSSE-NG structure layouts that have not been verified on this runtime): {}"sv, held);
			if (a_log) a_log("ENGINE_FIXES held back on 1.7.104 (structure layouts not verified): %s", held.c_str());
		}
#endif

		Memory::Install();
		Patches::Install();
		Fixes::Install();

		g_isPreloaded = true;
		if (a_log) a_log("ENGINE_FIXES=PASS (built-in SSE Engine Fixes %zu.%zu.%zu; settings files=%d; log=%s)", Version::MAJOR, Version::MINOR, Version::PATCH, files, logOpen ? "EngineFixes.log" : "none");
		return true;
	}

	bool Active() { return g_isPreloaded; }

	void OnDataLoaded()
	{
		if (!g_isPreloaded) return;

		if (Settings::General::bCleanSKSECoSaves.GetValue())
			Util::CoSaves::Clean();
		if (Settings::Patches::bSaveAddedSoundCategories.GetValue())
			Patches::SaveAddedSoundCategories::LoadVolumes();
		// need ini settings
		if (Settings::Fixes::bSaveScreenshots.GetValue())
			Fixes::SaveScreenshots::Install();
		// need to make sure enb dll has loaded
		if (Settings::Fixes::bTreeReflections.GetValue())
			Fixes::TreeReflections::Install();
		// need to detect community shaders
		if (Settings::Fixes::bBSLightingShaderParallaxBug.GetValue())
			Fixes::BSLightingShaderParallaxBug::Install();
		if (Settings::Warnings::bRefHandleLimit.GetValue()) {
			Warnings::WarnActiveRefrHandleCount(Settings::Warnings::uRefrMainMenuLimit.GetValue());
		}

		auto timeElapsed = std::chrono::high_resolution_clock::now() - start;
		logger::info("time to main menu {}"sv, std::chrono::duration_cast<std::chrono::milliseconds>(timeElapsed).count());
	}

	void OnPostLoadGame()
	{
		if (!g_isPreloaded) return;

		if (Settings::Warnings::bRefHandleLimit.GetValue()) {
			Warnings::WarnActiveRefrHandleCount(Settings::Warnings::uRefrLoadedGameLimit.GetValue());
		}
	}
}
