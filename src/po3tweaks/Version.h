#pragma once
// 元は cmake/Version.h.in から作る。取り込んだソースの版(コミット c53dc8a の vcpkg.json と CMakeLists.txt)に合わせて固定した。

namespace Version
{
	inline constexpr std::size_t MAJOR = 1;
	inline constexpr std::size_t MINOR = 16;
	inline constexpr std::size_t PATCH = 0;
	inline constexpr auto        NAME = "1.16.0"sv;
	inline constexpr auto        PROJECT = "po3_Tweaks"sv;
}
