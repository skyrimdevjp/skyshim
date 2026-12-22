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

		static Settings& Get();

		void Load(LogFn a_log = nullptr);

		std::uint32_t maxOpsPerFrame{ 500 };
		int           stackDumpTimeoutMs{ 15000 };

		bool fixToggleScriptsSave{ false };
		bool fixRecursionOverflow{ false };

		bool iniLoadOk{ true };
	};
}