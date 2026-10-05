#pragma once
// 取り込んだ SSE Engine Fixes の版(元は cmake/Version.h.in から作られる)。

namespace Version
{
	inline constexpr std::size_t MAJOR = 7;
	inline constexpr std::size_t MINOR = 0;
	inline constexpr std::size_t PATCH = 20;
	inline constexpr auto        NAME = "7.0.20"sv;
	inline constexpr auto        PROJECT = "EngineFixes"sv;
}
