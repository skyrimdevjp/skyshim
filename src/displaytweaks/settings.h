#pragma once
// SSE Display Tweaks 0.5.12(SlavicPotato、MIT。同じフォルダの LICENSE)の config.h、config.cpp と、render.cpp / window.cpp の LoadConfig を移植したもの。
// 移植元: https://github.com/SlavicPotato/SSEDisplayTweaks のコミット 41668a7。
// 変更: ini の読み取りを自作(元は、配布されていない sse-build-resources の INIReader)。項目の名前、範囲、既定値は元のまま。
// 0.5.25 の DLL も、ini に項目が無いときは、この既定値で動く(空の ini で起動して確かめた。docs/DISPLAY_TWEAKS_SPS_PLAN.md の 5.2)。
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace skyshim::displaytweaks
{
	// 「[節] 項目=値」の ini。節と項目の名前は、大文字と小文字を区別しない。行の先頭の # と ; は注釈。
	class Ini
	{
	public:
		bool Load(const std::filesystem::path& a_path);  // ファイルが無ければ false(中身は空)
		void Parse(std::string_view a_text);
		const std::string* Find(std::string_view a_section, std::string_view a_key) const;

	private:
		std::map<std::string, std::string> _values;  // "節\n項目" → 値(名前は小文字)
	};

	// SSEDisplayTweaks.ini と SSEDisplayTweaks_custom.ini。両方にあれば、_custom の値を使う。値として読めない文字のときは、既定値。
	struct IniPair
	{
		Ini main, custom;

		const std::string* Find(std::string_view a_section, std::string_view a_key) const;
		bool               Bool(std::string_view a_section, std::string_view a_key, bool a_default) const;
		std::int64_t       Int(std::string_view a_section, std::string_view a_key, std::int64_t a_default) const;
		float              Float(std::string_view a_section, std::string_view a_key, float a_default) const;
		std::string        Text(std::string_view a_section, std::string_view a_key, const char* a_default) const;
	};

	// フレーム制限を個別に設定できるメニュー。
	enum class MenuKind : std::uint8_t
	{
		kAny,  // 一時停止するメニュー全部([Render] UIFramerateLimit)
		kLoading, kInventory, kMagic, kGift, kBarter, kContainer, kFavorites, kJournal, kMap, kCustom, kMain, kRace, kPerk, kBook, kLockpick, kConsole, kTween, kSleepWait,
		kCount,
		kOther = kCount,
	};

	struct MenuLimit
	{
		float fps{ 0.0f };           // 正 = 制限、負 = 制限しないと明示、0 = 設定なし(kAny に従う)
		bool  disableVSync{ true };
	};

	struct Settings
	{
		// [Render]
		bool         fullscreen{ false }, borderless{ true };
		bool         upscale{ false }, upscalePrimaryMonitor{ true };
		bool         disableBufferResize{ false }, disableTargetResize{ false };
		bool         vsync{ true };
		std::uint32_t vsyncInterval{ 1 };
		int          swapEffect{ -1 };       // -1 = auto、0〜3 = discard、sequential、flip_sequential、flip_discard、-2 = 名前が不正(変えない)
		int          scalingMode{ -1 };      // -1 = 変えない、0〜2 = unspecified、centered、stretched
		int          maxRefreshRate{ 0 };
		int          bufferCount{ 0 };
		int          maxFrameLatency{ 0 };
		bool         tearing{ false };
		int          width{ -1 }, height{ -1 };  // 上書きする解像度。-1 = 上書きしない
		int          limitMode{ 0 };             // 0 = 表示の前に待つ、1 = 後に待つ
		float        gameLimit{ -1.0f };
		MenuLimit    menu[static_cast<int>(MenuKind::kCount)];
		int          loadingExtra{ 0 }, loadingExtraPostLoad{ 4 };  // 秒
		// [General]
		bool adjustGameSettings{ true };
		// [Window]
		bool disableGhosting{ false }, lockCursor{ false }, forceMinimize{ false }, autoCenter{ false };
		int  offsetX{ 0 }, offsetY{ 0 };

		bool HasLimits() const;
	};

	// a_prefs は、ゲームの SkyrimPrefs.ini(全画面と枠なしの設定、解像度の倍率の元)。
	Settings ReadSettings(const IniPair& a_ini, const Ini& a_prefs);

	MenuKind    KindOf(std::string_view a_menuName);
	const char* NameOf(MenuKind a_kind);
}
