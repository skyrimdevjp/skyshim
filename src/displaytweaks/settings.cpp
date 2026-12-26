#include "settings.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace skyshim::displaytweaks
{
	namespace
	{
		std::string Lower(std::string_view a_text)
		{
			std::string s(a_text);
			for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
			return s;
		}

		std::string_view Trim(std::string_view a_text)
		{
			constexpr std::string_view space = " \t\r\n";
			const auto first = a_text.find_first_not_of(space);
			if (first == std::string_view::npos) return {};
			return a_text.substr(first, a_text.find_last_not_of(space) - first + 1);
		}

		bool ToBool(const std::string* a_text, bool a_default)
		{
			if (!a_text) return a_default;
			const auto s = Lower(*a_text);
			if (s == "true" || s == "yes" || s == "on" || s == "1") return true;
			if (s == "false" || s == "no" || s == "off" || s == "0") return false;
			return a_default;
		}

		std::int64_t ToInt(const std::string* a_text, std::int64_t a_default)
		{
			if (!a_text) return a_default;
			char*      end = nullptr;
			const auto v = std::strtoll(a_text->c_str(), &end, 0);
			return end != a_text->c_str() ? v : a_default;
		}

		int Clamped(std::int64_t a_value, int a_low, int a_high) { return static_cast<int>(std::clamp<std::int64_t>(a_value, a_low, a_high)); }

		int IndexOf(const std::string& a_text, std::initializer_list<const char*> a_names, int a_notFound)
		{
			const auto s = Lower(a_text);
			int        i = 0;
			for (const auto* name : a_names) {
				if (s == name) return i;
				++i;
			}
			return a_notFound;
		}
	}

	bool Ini::Load(const std::filesystem::path& a_path)
	{
		std::ifstream file(a_path, std::ios::binary);
		if (!file) return false;
		const std::string text{ std::istreambuf_iterator<char>(file), {} };
		Parse(text);
		return true;
	}

	void Ini::Parse(std::string_view a_text)
	{
		if (a_text.starts_with("\xEF\xBB\xBF")) a_text.remove_prefix(3);
		std::string section;
		while (!a_text.empty()) {
			const auto end = a_text.find('\n');
			const auto line = Trim(a_text.substr(0, end));
			a_text.remove_prefix(end == std::string_view::npos ? a_text.size() : end + 1);
			if (line.empty() || line[0] == '#' || line[0] == ';') continue;
			if (line[0] == '[') {
				if (const auto close = line.find(']'); close != std::string_view::npos) section = Lower(Trim(line.substr(1, close - 1)));
				continue;
			}
			const auto eq = line.find('=');
			if (eq == std::string_view::npos) continue;
			_values[section + "\n" + Lower(Trim(line.substr(0, eq)))] = std::string(Trim(line.substr(eq + 1)));
		}
	}

	const std::string* Ini::Find(std::string_view a_section, std::string_view a_key) const
	{
		const auto it = _values.find(Lower(a_section) + "\n" + Lower(a_key));
		return it != _values.end() ? &it->second : nullptr;
	}

	const std::string* IniPair::Find(std::string_view a_section, std::string_view a_key) const
	{
		if (const auto* v = custom.Find(a_section, a_key)) return v;
		return main.Find(a_section, a_key);
	}

	bool         IniPair::Bool(std::string_view s, std::string_view k, bool d) const { return ToBool(Find(s, k), d); }
	std::int64_t IniPair::Int(std::string_view s, std::string_view k, std::int64_t d) const { return ToInt(Find(s, k), d); }

	float IniPair::Float(std::string_view s, std::string_view k, float d) const
	{
		const auto* text = Find(s, k);
		if (!text) return d;
		char*       end = nullptr;
		const float v = std::strtof(text->c_str(), &end);
		return end != text->c_str() && std::isfinite(v) ? v : d;
	}

	std::string IniPair::Text(std::string_view s, std::string_view k, const char* d) const
	{
		const auto* text = Find(s, k);
		return text ? *text : d;
	}

	bool Settings::HasLimits() const
	{
		// 負の値(制限しないと明示)も数える。元の MenuFramerateLimit::HasLimits と同じ。
		return gameLimit > 0.0f || std::any_of(std::begin(menu), std::end(menu), [](const MenuLimit& m) { return m.fps != 0.0f; });
	}

	Settings ReadSettings(const IniPair& a_ini, const Ini& a_prefs)
	{
		constexpr const char* R = "Render";
		constexpr const char* W = "Window";
		Settings s;
		const auto screenMode = [&](const char* a_key, const char* a_prefKey, bool a_default) {
			if (a_ini.Find(R, a_key)) return a_ini.Bool(R, a_key, a_default);
			return ToBool(a_prefs.Find("Display", a_prefKey), a_default);
		};
		s.fullscreen = screenMode("Fullscreen", "bFull Screen", false);
		s.borderless = screenMode("Borderless", "bBorderless", true);
		s.upscale = a_ini.Bool(R, "BorderlessUpscale", false) && !s.fullscreen && s.borderless;
		s.upscalePrimaryMonitor = a_ini.Bool(R, "BorderlessUpscaleRelativeToPrimaryMonitor", true);
		s.disableBufferResize = a_ini.Bool(R, "DisableBufferResizing", false);
		s.disableTargetResize = a_ini.Bool(R, "DisableTargetResizing", false);
		s.vsync = a_ini.Bool(R, "EnableVSync", true);
		s.vsyncInterval = static_cast<std::uint32_t>(Clamped(a_ini.Int(R, "VSyncPresentInterval", 1), 1, 4));
		s.maxRefreshRate = Clamped(a_ini.Int(R, "MaximumRefreshRate", 0), 0, 1000);
		s.swapEffect = IndexOf(a_ini.Text(R, "SwapEffect", "auto"), { "auto", "discard", "sequential", "flip_sequential", "flip_discard" }, -1) - 1;
		s.scalingMode = IndexOf(a_ini.Text(R, "ScalingMode", "default"), { "unspecified", "centered", "stretched" }, -1);
		s.bufferCount = Clamped(a_ini.Int(R, "SwapBufferCount", 0), -1, 8);
		s.maxFrameLatency = Clamped(a_ini.Int(R, "MaxFrameLatency", 0), 0, 16);
		s.tearing = a_ini.Bool(R, "EnableTearing", false);
		s.limitMode = Clamped(a_ini.Int(R, "FramerateLimitMode", 0), 0, 1);
		s.gameLimit = a_ini.Float(R, "FramerateLimit", -1.0f);

		const auto limit = [&](std::initializer_list<MenuKind> a_kinds, const char* a_key) {
			const MenuLimit m{ a_ini.Float(R, a_key, 0.0f), a_ini.Bool(R, std::string(a_key) + "VSyncOff", true) };
			for (const auto kind : a_kinds) s.menu[static_cast<int>(kind)] = m;
		};
		using enum MenuKind;
		limit({ kAny }, "UIFramerateLimit");
		limit({ kLoading }, "LoadingScreenFramerateLimit");
		limit({ kInventory, kMagic, kGift, kBarter, kContainer, kFavorites }, "UIFramerateLimitInventory");
		limit({ kJournal }, "UIFramerateLimitJournal");
		limit({ kMap }, "UIFramerateLimitMap");
		limit({ kCustom }, "UIFramerateLimitCustom");
		limit({ kMain }, "UIFramerateLimitMain");
		limit({ kRace }, "UIFramerateLimitRace");
		limit({ kPerk }, "UIFramerateLimitPerk");
		limit({ kBook }, "UIFramerateLimitBook");
		limit({ kLockpick }, "UIFramerateLimitLockpick");
		limit({ kConsole }, "UIFramerateLimitConsole");
		limit({ kTween }, "UIFramerateLimitTween");
		limit({ kSleepWait }, "UIFramerateLimitSleepWait");
		s.loadingExtra = Clamped(a_ini.Int(R, "LoadingScreenLimitExtraTime", 0), 0, 15);
		s.loadingExtraPostLoad = Clamped(a_ini.Int(R, "LoadingScreenLimitExtraTimePostLoad", 4), 0, 30);

		if (!s.fullscreen) {
			int        w = Clamped(ToInt(a_prefs.Find("Display", "iSize W"), 0), 0, 32768);
			int        h = Clamped(ToInt(a_prefs.Find("Display", "iSize H"), 0), 0, 32768);
			bool       change = false;
			const auto text = a_ini.Text(R, "Resolution", "");
			if (const auto x = text.find_first_of("xX"); x != std::string::npos) {
				const int tw = std::atoi(text.c_str()), th = std::atoi(text.c_str() + x + 1);
				if (tw > 0 && th > 0) { w = tw; h = th; change = true; }
			}
			if (const float scale = a_ini.Float(R, "ResolutionScale", -1.0f); scale > 0.0f && w > 0 && h > 0) {
				w = static_cast<int>(static_cast<float>(w) * scale);
				h = static_cast<int>(static_cast<float>(h) * scale);
				change = true;
			}
			if (change) { s.width = std::clamp(w, 32, 32768); s.height = std::clamp(h, 32, 32768); }
		}

		// 元の 0.5.12 は [General] から読む。配布の ini は [Main] に書いているので、ini で false にしても効かない。元の動作のままにしてある。
		s.adjustGameSettings = a_ini.Bool("General", "AdjustGameSettings", true);

		s.disableGhosting = a_ini.Bool(W, "DisableProcessWindowsGhosting", false);
		s.lockCursor = a_ini.Bool(W, "LockCursor", false);
		s.forceMinimize = a_ini.Bool(W, "ForceMinimize", false);
		s.autoCenter = !s.fullscreen && a_ini.Bool(W, "AutoCenter", false);
		s.offsetX = Clamped(a_ini.Int(W, "OffsetX", 0), -100000, 100000);
		s.offsetY = Clamped(a_ini.Int(W, "OffsetY", 0), -100000, 100000);
		return s;
	}

	namespace
	{
		struct MenuName { MenuKind kind; const char* menu; const char* text; };
		constexpr MenuName kMenus[] = {
			{ MenuKind::kAny, "", "UI" }, { MenuKind::kLoading, "Loading Menu", "Loading screen" }, { MenuKind::kInventory, "InventoryMenu", "Inventory" },
			{ MenuKind::kMagic, "MagicMenu", "Magic" }, { MenuKind::kGift, "GiftMenu", "Gift" }, { MenuKind::kBarter, "BarterMenu", "Barter" },
			{ MenuKind::kContainer, "ContainerMenu", "Container" }, { MenuKind::kFavorites, "FavoritesMenu", "Favorites" }, { MenuKind::kJournal, "Journal Menu", "Journal" },
			{ MenuKind::kMap, "MapMenu", "Map" }, { MenuKind::kCustom, "CustomMenu", "Custom" }, { MenuKind::kMain, "Main Menu", "Main" },
			{ MenuKind::kRace, "RaceSex Menu", "Race" }, { MenuKind::kPerk, "StatsMenu", "Perk" }, { MenuKind::kBook, "Book Menu", "Book" },
			{ MenuKind::kLockpick, "Lockpicking Menu", "Lockpicking" }, { MenuKind::kConsole, "Console", "Console" }, { MenuKind::kTween, "TweenMenu", "Tween" },
			{ MenuKind::kSleepWait, "Sleep/Wait Menu", "Sleep/Wait" },
		};
	}

	MenuKind KindOf(std::string_view a_menuName)
	{
		for (const auto& m : kMenus) if (*m.menu && Lower(a_menuName) == Lower(m.menu)) return m.kind;
		return MenuKind::kOther;
	}

	const char* NameOf(MenuKind a_kind)
	{
		for (const auto& m : kMenus) if (m.kind == a_kind) return m.text;
		return "?";
	}
}
