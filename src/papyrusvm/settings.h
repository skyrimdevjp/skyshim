#pragma once

#include <SimpleIni.h>
#include <cstdint>

namespace skyshim::papyrusvm
{
	struct Settings
	{
		static Settings& Get();

		void Load();

		std::uint32_t maxOpsPerFrame{ 500 };
		int           stackDumpTimeoutMs{ 15000 };

		bool fixToggleScriptsSave{ false };
		bool fixRecursionOverflow{ false };
	};
}