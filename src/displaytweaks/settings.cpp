#include "settings.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>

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

		// 値の後ろの注釈(空白の後の ; か #)を除く。
		std::string_view Value(std::string_view a_text)
		{
			for (std::size_t i = 1; i < a_text.size(); ++i)
				if ((a_text[i] == ';' || a_text[i] == '#') && (a_text[i - 1] == ' ' || a_text[i - 1] == '\t')) return Trim(a_text.substr(0, i));
			return !a_text.empty() && (a_text[0] == ';' || a_text[0] == '#') ? std::string_view{} : a_text;
		}

		std::optional<bool> ToBool(std::string_view a_text)
		{
			const auto s = Lower(Value(a_text));
			if (s == "true" || s == "yes" || s == "on" || s == "1") return true;
			if (s == "false" || s == "no" || s == "off" || s == "0") return false;
			return std::nullopt;
		}

		// 全体が 1 つの数(後ろに a_units のどれかが付いてよい)のときだけ読む。
		std::optional<double> ToNumber(std::string_view a_text, std::initializer_list<const char*> a_units = {})
		{
			const std::string s(Value(a_text));
			if (s.empty() || !((s[0] >= '0' && s[0] <= '9') || s[0] == '-' || s[0] == '+' || s[0] == '.')) return std::nullopt;
			char*        end = nullptr;
			const double v = std::strtod(s.c_str(), &end);
			if (end == s.c_str() || !std::isfinite(v)) return std::nullopt;
			const auto rest = Lower(Trim(end));
			if (!rest.empty() && std::none_of(a_units.begin(), a_units.end(), [&](const char* u) { return rest == u; })) return std::nullopt;
			return v;
		}

		std::optional<double> ToWhole(std::string_view a_text)
		{
			const auto v = ToNumber(a_text);
			return v && *v == std::floor(*v) ? v : std::nullopt;
		}

		// _custom、本体の順に、a_parse が読めた最初の値。読めない値は、記録して飛ばす。
		template <class T, class Parse>
		std::optional<T> First(const IniPair& a_ini, std::string_view a_section, std::string_view a_key, const char* a_reason, Parse&& a_parse)
		{
			for (const auto* ini : { &a_ini.custom, &a_ini.main }) {
				const auto* text = ini->Find(a_section, a_key);
				if (!text) continue;
				if (const auto v = a_parse(*text)) return static_cast<T>(*v);
				a_ini.Warn(a_section, a_key, *text, a_reason);
			}
			return std::nullopt;
		}

		std::vector<std::string> Names(std::string_view a_text)
		{
			std::vector<std::string> out;
			while (!a_text.empty()) {
				const auto end = a_text.find(',');
				if (const auto name = Trim(a_text.substr(0, end)); !name.empty()) out.push_back(Lower(name));
				a_text.remove_prefix(end == std::string_view::npos ? a_text.size() : end + 1);
			}
			return out;
		}
	}

	namespace
	{
		// 空白で区切った a_least〜a_most 個の数。1 つでも読めないか、範囲の外なら空。
		std::vector<float> Numbers(std::string_view a_text, std::size_t a_least, std::size_t a_most, double a_low, double a_high)
		{
			std::vector<float> out;
			for (auto rest = Trim(Value(a_text)); !rest.empty();) {
				const auto end = rest.find_first_of(" \t");
				const auto v = ToNumber(rest.substr(0, end));
				if (!v || *v < a_low || *v > a_high || out.size() == a_most) return {};
				out.push_back(static_cast<float>(*v));
				rest = end == std::string_view::npos ? std::string_view{} : Trim(rest.substr(end));
			}
			return out.size() < a_least ? std::vector<float>{} : out;
		}

		OsdSettings ReadOsd(const IniPair& a_ini)
		{
			constexpr const char* O = "OSD";
			using Osd = OsdSettings;
			OsdSettings s;
			s.enabled = a_ini.Bool(O, "Enable", false);
			s.havok = a_ini.Bool("HAVOK", "OSDStatsEnabled", false);
			s.budget = a_ini.Bool("Papyrus", "OSDStatsEnabled", false);
			s.overstressed = a_ini.Bool("Papyrus", "OSDWarnVMOverstressed", true);
			if (!s.enabled) return s;
			s.initiallyOn = a_ini.Bool(O, "InitiallyOn", true);
			s.autoScale = a_ini.Bool(O, "AutoScale", true);
			s.scaleToWindow = a_ini.Bool(O, "ScaleToWindow", true);
			s.interval = a_ini.Float(O, "UpdateInterval", 1.0f, 0.01f, 900.0f);
			constexpr std::uint8_t combos[] = { 0x2A, 0x36, 0x1D, 0x9D, 0x38, 0xB8, 0xDB, 0xDC };  // 左右の Shift、Ctrl、Alt、Win
			const int combo = a_ini.Int(O, "ComboKey", 1, -100000, 100000);
			s.comboKey = combos[combo >= 1 && combo <= 8 ? combo - 1 : 0];
			const int key = a_ini.Int(O, "ToggleKey", 0xD2, -100000, 100000);
			if (key > 0 && key < 256) s.toggleKey = static_cast<std::uint32_t>(key);
			else a_ini.Warn(O, "ToggleKey", std::to_string(key), "not a key, Insert is used");
			const int align = a_ini.Int(O, "Align", 1, -100000, 100000);
			s.align = align >= 1 && align <= 4 ? align : 1;
			s.outline = a_ini.Float(O, "OutlineOffset", 1.0f, -20.0f, 20.0f);
			s.fontFile = std::string(Value(a_ini.Raw(O, "FontFile", "")));

			const auto list = [&](const char* a_key, std::size_t a_least, std::size_t a_most, double a_low, double a_high) {
				const auto text = a_ini.Raw(O, a_key, "");
				auto       v = Numbers(text, a_least, a_most, a_low, a_high);
				if (v.empty() && !text.empty()) a_ini.Warn(O, a_key, text, "not usable numbers, the default is used");
				return v;
			};
			if (const auto v = list("Offset", 1, 2, -100000.0, 100000.0); !v.empty()) { s.offsetX = v[0]; if (v.size() > 1) s.offsetY = v[1]; }
			if (const auto v = list("Scale", 1, 2, 0.05, 20.0); !v.empty()) { s.scaleX = v[0]; s.scaleY = v.back(); }
			const auto color = [&](const char* a_key, float (&a_out)[4]) {
				const auto v = list(a_key, 3, 4, 0.0, 255.0);
				for (std::size_t i = 0; i < v.size(); ++i) a_out[i] = v[i] / 255.0f;
			};
			color("Color", s.color);
			color("OutlineColor", s.outlineColor);

			constexpr struct { const char* name; std::uint32_t flag; } items[] = {
				{ "fps", Osd::kFps }, { "bare_fps", Osd::kBareFps }, { "frametime", Osd::kFrametime }, { "bare_frametime", Osd::kBareFrametime }, { "counter", Osd::kCounter }, { "vram", Osd::kVram },
				{ "all", Osd::kFps | Osd::kFrametime | Osd::kCounter | Osd::kVram },
			};
			s.show = 0;
			for (const auto& name : Names(a_ini.Raw(O, "Show", "fps,frametime"))) {
				const auto* const it = std::find_if(std::begin(items), std::end(items), [&](const auto& i) { return name == i.name; });
				if (it != std::end(items)) s.show |= it->flag;
				else a_ini.Warn(O, "Show", name, "unknown item, ignored");
			}
			return s;
		}
	}

	bool Ini::Load(const std::filesystem::path& a_path)
	{
		std::ifstream file(a_path, std::ios::binary);
		if (!file) return false;
		const std::string text{ std::istreambuf_iterator<char>(file), {} };
		if (text.starts_with("\xFF\xFE") || text.starts_with("\xFE\xFF")) return false;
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

	void IniPair::Warn(std::string_view s, std::string_view k, std::string_view v, const char* a_reason) const
	{
		if (v.size() > 80) v = v.substr(0, 80);
		auto text = "[" + std::string(s) + "] " + std::string(k) + "=" + std::string(v) + ": " + a_reason;
		if (std::find(warnings.begin(), warnings.end(), text) == warnings.end()) warnings.push_back(std::move(text));
	}

	bool IniPair::Has(std::string_view s, std::string_view k) const { return custom.Find(s, k) || main.Find(s, k); }

	bool IniPair::Bool(std::string_view s, std::string_view k, bool d) const { return First<bool>(*this, s, k, "not true or false, ignored", ToBool).value_or(d); }

	int IniPair::Int(std::string_view s, std::string_view k, int d, int a_low, int a_high) const
	{
		const auto v = First<double>(*this, s, k, "not a whole number, ignored", ToWhole);
		if (!v) return d;
		const double c = std::clamp<double>(*v, a_low, a_high);
		if (c != *v) Warn(s, k, std::to_string(*v), "out of range, limited");
		return static_cast<int>(c);
	}

	float IniPair::Float(std::string_view s, std::string_view k, float d, float a_low, float a_high) const
	{
		const auto v = First<double>(*this, s, k, "not a number, ignored", [](std::string_view t) { return ToNumber(t); });
		if (!v) return d;
		const double c = std::clamp<double>(*v, a_low, a_high);
		if (c != *v) Warn(s, k, std::to_string(*v), "out of range, limited");
		return static_cast<float>(c);
	}

	float IniPair::Fps(std::string_view s, std::string_view k, float d) const
	{
		const auto v = First<double>(*this, s, k, "not a usable frame rate (use frames per second), ignored", [](std::string_view t) {
			auto n = ToNumber(t, { "fps", "hz" });
			if (n && *n > 0.0 && *n < 5.0) n.reset();
			return n;
		});
		if (!v) return d;
		if (*v > 1000.0) Warn(s, k, std::to_string(*v), "limited to 1000");
		return static_cast<float>(std::clamp(*v, -1000.0, 1000.0));
	}

	int IniPair::Word(std::string_view s, std::string_view k, std::initializer_list<const char*> a_words, int d) const
	{
		bool       unknown = false;
		const auto v = First<int>(*this, s, k, "unknown value, ignored", [&](std::string_view t) -> std::optional<int> {
			const auto word = Lower(Value(t));
			int        i = 0;
			for (const auto* w : a_words) {
				if (word == w) return i;
				++i;
			}
			unknown |= !word.empty();
			return std::nullopt;
		});
		return v ? *v : unknown ? -1 : d;
	}

	std::string IniPair::Raw(std::string_view s, std::string_view k, const char* d) const
	{
		if (const auto* v = custom.Find(s, k)) return *v;
		if (const auto* v = main.Find(s, k)) return *v;
		return d;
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
			// ini に無いか、読めないときは、ゲームの設定に従う。
			const auto* pref = a_prefs.Find("Display", a_prefKey);
			return a_ini.Bool(R, a_key, pref ? ToBool(*pref).value_or(a_default) : a_default);
		};
		s.fullscreen = screenMode("Fullscreen", "bFull Screen", false);
		s.borderless = screenMode("Borderless", "bBorderless", true);
		s.upscale = a_ini.Bool(R, "BorderlessUpscale", false) && !s.fullscreen && s.borderless;
		s.upscalePrimaryMonitor = a_ini.Bool(R, "BorderlessUpscaleRelativeToPrimaryMonitor", true);
		s.disableBufferResize = a_ini.Bool(R, "DisableBufferResizing", false);
		s.disableTargetResize = a_ini.Bool(R, "DisableTargetResizing", false);
		s.vsync = a_ini.Bool(R, "EnableVSync", true);
		s.vsyncInterval = static_cast<std::uint32_t>(a_ini.Int(R, "VSyncPresentInterval", 1, 1, 4));
		s.maxRefreshRate = a_ini.Int(R, "MaximumRefreshRate", 0, 0, 1000);
		s.swapEffect = a_ini.Word(R, "SwapEffect", { "auto", "discard", "sequential", "flip_sequential", "flip_discard" }, 0) - 1;
		s.scalingMode = a_ini.Word(R, "ScalingMode", { "unspecified", "centered", "stretched" }, -1);
		s.bufferCount = a_ini.Int(R, "SwapBufferCount", 0, -1, 8);
		s.maxFrameLatency = a_ini.Int(R, "MaxFrameLatency", 0, 0, 16);
		s.tearing = a_ini.Bool(R, "EnableTearing", false);
		s.limitMode = a_ini.Int(R, "FramerateLimitMode", 0, 0, 1);
		s.gameLimit = a_ini.Fps(R, "FramerateLimit", -1.0f);

		const auto limit = [&](std::initializer_list<MenuKind> a_kinds, const char* a_key) {
			const MenuLimit m{ a_ini.Fps(R, a_key, 0.0f), a_ini.Bool(R, std::string(a_key) + "VSyncOff", true) };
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
		s.loadingExtra = a_ini.Int(R, "LoadingScreenLimitExtraTime", 0, 0, 15);
		s.loadingExtraPostLoad = a_ini.Int(R, "LoadingScreenLimitExtraTimePostLoad", 4, 0, 30);

		if (!s.fullscreen) {
			// 1 辺は、D3D11 の上限の 16384 まで。それを超える画面は作れない。
			constexpr double kLow = 32.0, kHigh = 16384.0;
			const auto       size = [&](const char* a_key) { const auto* t = a_prefs.Find("Display", a_key); return t ? ToWhole(*t).value_or(0.0) : 0.0; };
			const auto       valid = [&](double a_value) { return a_value >= kLow && a_value <= kHigh; };
			double           w = size("iSize W"), h = size("iSize H");
			bool             change = false;
			struct Size { double w, h; };
			std::optional<Size> set;
			for (const auto* ini : { &a_ini.custom, &a_ini.main }) {
				const auto* text = ini->Find(R, "Resolution");
				if (!text) continue;
				const auto value = Value(*text);
				if (const auto x = value.find_first_of("xX"); x != std::string_view::npos) {
					const auto tw = ToWhole(Trim(value.substr(0, x))), th = ToWhole(Trim(value.substr(x + 1)));
					if (tw && th && valid(*tw) && valid(*th)) { set = Size{ *tw, *th }; break; }
				}
				if (!value.empty()) a_ini.Warn(R, "Resolution", *text, "not a usable size (for example 1920x1080), ignored");
			}
			if (set) { w = set->w; h = set->h; change = true; }
			if (a_ini.Has(R, "ResolutionScale")) {
				const auto scale = First<double>(a_ini, R, "ResolutionScale", "not a number, ignored", [](std::string_view t) { return ToNumber(t); }).value_or(-1.0);
				if (scale > 0.0 && valid(w) && valid(h)) {
					if (valid(std::floor(w * scale)) && valid(std::floor(h * scale))) { w = std::floor(w * scale); h = std::floor(h * scale); change = true; }
					else a_ini.Warn(R, "ResolutionScale", std::to_string(scale), "the size would be unusable, ignored");
				}
			}
			if (change) { s.width = static_cast<int>(w); s.height = static_cast<int>(h); }
		}

		// 元の 0.5.12 は [General] から読む。配布の ini は [Main] に書いているので、ini で false にしても効かない。元の動作のままにしてある。
		s.adjustGameSettings = a_ini.Bool("General", "AdjustGameSettings", true);
		// 配布の ini は [Main] に置いているが、元は [General] から読む(0.5.12)。動作は元に合わせ、効いていないことだけを知らせる。
		if (!a_ini.Has("General", "AdjustGameSettings") && !a_ini.Bool("Main", "AdjustGameSettings", true)) a_ini.Warn("Main", "AdjustGameSettings", "false", "read from [General] only, as in the original; ignored");

		s.disableGhosting = a_ini.Bool(W, "DisableProcessWindowsGhosting", false);
		s.lockCursor = a_ini.Bool(W, "LockCursor", false);
		s.forceMinimize = a_ini.Bool(W, "ForceMinimize", false);
		s.autoCenter = !s.fullscreen && a_ini.Bool(W, "AutoCenter", false);
		s.offsetX = a_ini.Int(W, "OffsetX", 0, -100000, 100000);
		s.offsetY = a_ini.Int(W, "OffsetY", 0, -100000, 100000);

		constexpr const char* H = "HAVOK";
		constexpr const char* C = "Controls";
		constexpr const char* M = "Miscellaneous";
		constexpr const char* P = "Papyrus";
		s.havok.enabled = a_ini.Bool(H, "Enabled", false);
		s.havok.dynamic = a_ini.Bool(H, "DynamicMaxTimeScaling", true);
		s.havok.minFps = (std::max)(a_ini.Fps(H, "MinimumFramerate", 60.0f), 30.0f);
		if (const float v = a_ini.Fps(H, "MaximumFramerate", 0.0f); v > 0.0f) s.havok.maxFps = (std::max)(v, 30.0f);
		s.havok.complexOffset = a_ini.Float(H, "MaxTimeComplexOffset", 30.0f, 0.0f, 30.0f);
		s.havok.performance = a_ini.Bool(H, "PerformanceMode", false);
		s.havok.damagePatch = a_ini.Bool(H, "PhysicsDamagePatch", true);
		s.havok.damageMult = a_ini.Float(H, "PhysicsDamageMult", 1.0f, 0.0f, 1.0f);

		auto& c = s.controls;
		c.movement = a_ini.Bool(C, "ThirdPersonMovementFix", true);
		c.movementThreshold = a_ini.Float(C, "MovementThreshold", 0.25f, 0.01f, 5.0f);
		c.sitting = a_ini.Bool(C, "SittingHorizontalLookSensitivityFix", true);
		c.map = a_ini.Bool(C, "MapMoveKeyboardSpeedFix", true);
		c.mapSpeed = a_ini.Float(C, "MapMoveKeyboardSpeedMult", 1.0f, -20.0f, 20.0f);
		c.vanityCamera = a_ini.Bool(C, "AutoVanityCameraSpeedFix", true);
		c.dialogue = a_ini.Bool(C, "DialogueLookSpeedFix", true);
		c.dialogueEdge = a_ini.Bool(C, "DialogueLookSmoothEdge", false);
		c.gamepadCursor = a_ini.Bool(C, "GamepadCursorSpeedFix", true);
		c.lockpick = a_ini.Bool(C, "LockpickRotationSpeedFix", true);
		c.freeCameraVertical = a_ini.Bool(C, "FreeCameraVerticalSensitivityFix", true);
		c.freeCameraMove = a_ini.Bool(C, "FreeCameraMovementSpeedFix", true);
		c.verticalLook = a_ini.Bool(C, "VerticalLookSensitivityFix", true);
		c.slowTimeCamera = a_ini.Bool(C, "SlowTimeCameraMovementFix", true);

		s.misc.skipMissingIni = a_ini.Bool(M, "SkipMissingPluginINI", true);
		s.misc.loadScreenFilter = a_ini.Bool(M, "LoadScreenFilter", false);
		s.misc.noLensFlare = a_ini.Bool(M, "DisableWeatherLensFlare", false);
		s.misc.noActorFade = a_ini.Bool(M, "DisableActorFade", false);
		s.misc.noPlayerFade = a_ini.Bool(M, "DisablePlayerFade", false);
		for (auto& name : Names(a_ini.Raw(M, "LoadScreenBlock", "All"))) {
			if (name == "all") { s.misc.blockAll = true; break; }
			s.misc.block.push_back(std::move(name));
		}
		for (auto& name : Names(a_ini.Raw(M, "LoadScreenAllow", ""))) {
			if (name == "all") break;
			s.misc.allow.push_back(std::move(name));
		}

		s.papyrus.expressionFix = a_ini.Bool(P, "SetExpressionOverridePatch", false);
		s.papyrus.dynamicBudget = a_ini.Bool(P, "DynamicUpdateBudget", false);
		s.papyrus.budgetBase = a_ini.Float(P, "UpdateBudgetBase", 1.2f, 0.1f, 4.0f);
		s.papyrus.budgetMaxFps = a_ini.Float(P, "BudgetMaxFPS", 144.0f, 60.0f, 300.0f);
		s.osd = ReadOsd(a_ini);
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
