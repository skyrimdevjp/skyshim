#pragma once
// SSE Display Tweaks 0.5.12(SlavicPotato、MIT。同じフォルダの LICENSE)の config.h、config.cpp と、各機能の LoadConfig を移植したもの。
// 移植元: https://github.com/SlavicPotato/SSEDisplayTweaks のコミット 41668a7。
// 変更: ini の読み取りを自作(元は、配布されていない sse-build-resources の INIReader)。項目の名前、範囲、既定値は元のまま。
// 正しい値の意味は変えず、読めない値(文字の混ざった数、空欄、NaN、桁あふれ、ありえない大きさ)だけを、使わずにログへ書く。
// 使わないときは、_custom → 本体 → 既定値の順に、次の値を使う。元は「16.7ms」を 16.7 と読む、10 進の「010」を 8 と読むなど、途中まで読めればその数を使う。
// 0.5.25 の DLL も、ini に項目が無いときは、この既定値で動く(空の ini で起動して確かめた。docs/DISPLAY_TWEAKS_SPS_PLAN.md の 5.2)。
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace skyshim::displaytweaks
{
	// 「[節] 項目=値」の ini。節と項目の名前は、大文字と小文字を区別しない。行の先頭の # と ; は注釈。
	class Ini
	{
	public:
		bool Load(const std::filesystem::path& a_path);  // ファイルが無いか、読めない文字コード(UTF-16)なら false(中身は空)
		void Parse(std::string_view a_text);
		const std::string* Find(std::string_view a_section, std::string_view a_key) const;

	private:
		std::map<std::string, std::string> _values;  // "節\n項目" → 値(名前は小文字)
	};

	// SSEDisplayTweaks.ini と SSEDisplayTweaks_custom.ini。両方にあれば、_custom の値を使う。
	struct IniPair
	{
		Ini main, custom;

		// 使わなかった値の説明。ログに書く。
		mutable std::vector<std::string> warnings;

		bool Has(std::string_view a_section, std::string_view a_key) const;
		bool Bool(std::string_view a_section, std::string_view a_key, bool a_default) const;
		// 範囲の外の値は、範囲の端にする(元と同じ)。
		int   Int(std::string_view a_section, std::string_view a_key, int a_default, int a_low, int a_high) const;
		float Float(std::string_view a_section, std::string_view a_key, float a_default, float a_low, float a_high) const;
		// 1 秒あたりの枚数。「60」「60fps」「60 Hz」。0 と負の値は、そのまま返す(意味は項目による)。
		// 0 より大きく 5 未満の値は、秒やミリ秒で書いた間違いと見て使わない。1000 を超える値は 1000 にする。
		float Fps(std::string_view a_section, std::string_view a_key, float a_default) const;
		// 決まった語。無ければ a_default の番号、知らない語なら -1。
		int Word(std::string_view a_section, std::string_view a_key, std::initializer_list<const char*> a_words, int a_default) const;
		// 書いてあるとおりの文字(空欄も、空欄という値)。
		std::string Raw(std::string_view a_section, std::string_view a_key, const char* a_default) const;
		void        Warn(std::string_view a_section, std::string_view a_key, std::string_view a_value, const char* a_reason) const;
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

	// [OSD] と、ほかの節の OSD の項目。
	struct OsdSettings
	{
		enum Show : std::uint32_t { kFps = 1, kBareFps = 2, kFrametime = 4, kBareFrametime = 8, kCounter = 16, kVram = 32 };

		bool          enabled{ false }, initiallyOn{ true }, autoScale{ true }, scaleToWindow{ true };
		bool          havok{ false }, budget{ false }, overstressed{ true };
		std::uint32_t show{ kFps | kFrametime };
		float         interval{ 1.0f };                      // 秒
		std::uint32_t comboKey{ 0x2A }, toggleKey{ 0xD2 };  // DirectInput の番号(左 Shift と Insert)
		int           align{ 1 };                            // 1〜4 = 左上、右上、左下、右下
		float         offsetX{ 4.0f }, offsetY{ 4.0f }, scaleX{ 1.0f }, scaleY{ 1.0f }, outline{ 1.0f };
		float         color[4]{ 1.0f, 1.0f, 1.0f, 1.0f }, outlineColor[4]{ 0.0f, 0.0f, 0.0f, 1.0f };
		std::string   fontFile;  // Data\SKSE\Plugins\SDTFonts の中の名前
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
		// [HAVOK]
		struct
		{
			bool  enabled{ false }, dynamic{ true }, performance{ false }, damagePatch{ true };
			float minFps{ 60.0f }, maxFps{ 0.0f };  // maxFps 0 = 自動
			float complexOffset{ 30.0f }, damageMult{ 1.0f };
		} havok;
		// [Controls]
		struct
		{
			bool  movement{ true }, sitting{ true }, map{ true }, vanityCamera{ true }, dialogue{ true }, dialogueEdge{ false }, gamepadCursor{ true }, lockpick{ true };
			bool  freeCameraVertical{ true }, freeCameraMove{ true };
			bool  verticalLook{ true }, slowTimeCamera{ true };  // 1.5.97 では、外部の版も何もしない
			float movementThreshold{ 0.25f }, mapSpeed{ 1.0f };
		} controls;
		// [Miscellaneous]
		struct
		{
			bool                     skipMissingIni{ true }, loadScreenFilter{ false }, noLensFlare{ false }, noActorFade{ false }, noPlayerFade{ false };
			bool                     blockAll{ false };
			std::vector<std::string> allow, block;  // プラグインの名前(小文字)
		} misc;
		// [Papyrus]
		struct
		{
			bool  expressionFix{ false }, dynamicBudget{ false };
			float budgetBase{ 1.2f }, budgetMaxFps{ 144.0f };
		} papyrus;
		OsdSettings osd;

		bool HasLimits() const;
	};

	// a_prefs は、ゲームの SkyrimPrefs.ini(全画面と枠なしの設定、解像度の倍率の元)。
	Settings ReadSettings(const IniPair& a_ini, const Ini& a_prefs);

	MenuKind    KindOf(std::string_view a_menuName);
	const char* NameOf(MenuKind a_kind);
}
