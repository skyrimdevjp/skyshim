#include "menu_settings.h"

#include "../displaytweaks/settings.h"

#include <charconv>

namespace skyshim::menuframework
{
	std::uint32_t KeyFromName(std::string_view a_name)
	{
		std::string name;
		for (const char c : a_name) name += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
		if (name.starts_with("0x")) {
			std::uint32_t code = 0;
			const auto    end = name.data() + name.size();
			const auto    result = std::from_chars(name.data() + 2, end, code, 16);
			return result.ec == std::errc{} && result.ptr == end && code <= 0xFF ? code : 0;
		}
		// DirectInput の番号は、キーボードの並び(US 配列)の順。
		constexpr struct { std::uint32_t first; std::string_view keys; } rows[] = { { 0x02, "1234567890" }, { 0x10, "qwertyuiop" }, { 0x1E, "asdfghjkl" }, { 0x2C, "zxcvbnm" } };
		if (name.size() == 1)
			for (const auto& row : rows)
				if (const auto at = row.keys.find(name[0]); at != std::string_view::npos) return row.first + static_cast<std::uint32_t>(at);
		constexpr struct { std::string_view name; std::uint32_t code; } names[] = {
			{ "f1", 0x3B }, { "f2", 0x3C }, { "f3", 0x3D }, { "f4", 0x3E }, { "f5", 0x3F }, { "f6", 0x40 }, { "f7", 0x41 }, { "f8", 0x42 }, { "f9", 0x43 }, { "f10", 0x44 }, { "f11", 0x57 }, { "f12", 0x58 },
			{ "insert", 0xD2 }, { "delete", 0xD3 }, { "home", 0xC7 }, { "end", 0xCF }, { "pageup", 0xC9 }, { "pagedown", 0xD1 },
			{ "tab", 0x0F }, { "backspace", 0x0E }, { "backslash", 0x2B }, { "scrolllock", 0x46 }, { "pause", 0xC5 },
		};
		for (const auto& n : names) if (n.name == name) return n.code;
		return 0;
	}

	MenuSettings ReadMenuSettings(const std::filesystem::path& a_path, std::vector<std::string>& a_warnings)
	{
		// 値の読み方は Display Tweaks の設定と共通。
		displaytweaks::IniPair ini;
		ini.main.Load(a_path);
		MenuSettings s;
		if (const auto* const name = ini.main.Find("General", "ToggleKey")) {
			if (const auto key = KeyFromName(*name)) s.toggleKey = key;
			else ini.Warn("General", "ToggleKey", *name, "unknown key, using F1");
		}
		s.freezeTime = ini.Bool("General", "FreezeTimeOnMenu", s.freezeTime);
		s.blur = ini.Bool("General", "BlurBackgroundOnMenu", s.blur);
		if (const int style = ini.Word("General", "MenuStyle", { "skyrim", "modern", "default" }, 0); style >= 0) s.style = static_cast<Style>(style);
		s.fontSize = ini.Float("General", "FontSize", s.fontSize, 10.0f, 60.0f);
		a_warnings = ini.warnings;
		return s;
	}
}
