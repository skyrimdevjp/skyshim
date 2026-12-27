#pragma once
// メニューの設定(Data\SKSE\Plugins\SkyshimMenuFramework.ini)。項目と既定値は SDK の SKSEMenuFramework.ini と同じで、FontSize だけを足した。
#include "host_api.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace skyshim::menuframework
{
	struct MenuSettings
	{
		std::uint32_t toggleKey{ 0x3B };  // DirectInput の番号
		bool          freezeTime{ true }, blur{ true };
		Style         style{ Style::kSkyrim };
		float         fontSize{ 20.0f };
	};

	// 「f1」「insert」「a」などの名前(大文字と小文字は区別しない)か、「0x3B」のような番号。分からなければ 0。
	std::uint32_t KeyFromName(std::string_view a_name);

	// ファイルや項目が無ければ既定値。読めない値は a_warnings に書いて、既定値を使う。
	MenuSettings ReadMenuSettings(const std::filesystem::path& a_path, std::vector<std::string>& a_warnings);
}
