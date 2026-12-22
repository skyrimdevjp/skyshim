#pragma once

#include "patch_report.h"

#include <SimpleIni.h>
#include <cstdint>

namespace skyshim::papyrusvm
{
	struct Settings
	{
		// 第2回レビュー: 制御フロー・ABI 未検証のパッチは INI true でも適用しない。
		static constexpr bool kVerifiedToggleScriptsPatch = false;
		static constexpr bool kVerifiedRecursionPatch = false;

		enum class IniLoadState
		{
			Missing,
			Ok,
			Failed,
		};

		static Settings& Get();

		void Load(LogFn a_log = nullptr);

		std::uint32_t maxOpsPerFrame{ 500 };
		int           stackDumpTimeoutMs{ 15000 };

		bool fixToggleScriptsSave{ false };
		bool fixRecursionOverflow{ false };

		// true: 外部 PapyrusTweaks.dll があるとき内蔵パッチを適用しない（重複書き換え回避）
		bool preferExternalPapyrusTweaks{ false };

		IniLoadState iniLoadState{ IniLoadState::Missing };
	};
}