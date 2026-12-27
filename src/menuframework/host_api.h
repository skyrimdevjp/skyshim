#pragma once
// skyshim.dll(ゲームの側。menuframework.cpp)と skyshim_menuframework.dll(ImGui の側。host.cpp)の間の受け渡し。自作。
// host.cpp はゲームにも CommonLib にも依存しない(tests/menuframework_test.cpp で、ゲーム無しで確かめる)。
#include <cstdint>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;

namespace skyshim::menuframework
{
	using LogFn = void (*)(const char*, ...);

	enum class Style : std::int32_t { kSkyrim, kModern, kDefault };

	struct HostSettings
	{
		Style          style{ Style::kSkyrim };
		std::uint32_t  toggleKey{ 0x3B };   // DirectInput の番号(0x3B = F1)
		float          fontSize{ 20.0f };   // 画面の高さが 1080 のときの大きさ。ほかの高さでは、比例して変える
		const wchar_t* fontDir{ L"" };      // SkyrimMenuFont.ttf と fa-*.ttf を探すフォルダ
		const wchar_t* layoutFile{ L"" };   // ウィンドウの位置と大きさの保存先。空なら保存しない
		LogFn          log{ nullptr };
	};

	// ゲームパッドのボタン(XInput のビット)以外の番号。
	enum : std::uint32_t { kPadLeftTrigger = 9, kPadRightTrigger = 10 };

	struct HostApi
	{
		std::uint32_t version;  // kHostApiVersion

		void (*Configure)(const HostSettings& a_settings);  // 最初に 1 回。文字列は写す
		// どれかのウィンドウが開いている(入力はメニューのもの)。どのスレッドから呼んでもよい。
		bool (*IsActive)();
		// 入力。戻り値が true なら、その入力はメニューのもの(ゲームに渡さない)。
		// Key だけは、閉じているときも呼ぶ(切り替えのキーを見る。項目が 1 つも無ければ開かない)。a_key は DirectInput の番号。
		bool (*Key)(std::uint32_t a_key, bool a_down);
		void (*MouseMove)(float a_dx, float a_dy);
		void (*MouseButton)(int a_button, bool a_down);  // 0 = 左、1 = 右、2 = 中
		void (*MouseWheel)(float a_amount);
		void (*Pad)(std::uint32_t a_button, bool a_down);
		// 表示の直前に、表示のスレッドで呼ぶ。閉じていれば何もしない。最初に開いたときに、文字などを準備する。
		void (*Render)(ID3D11Device* a_device, ID3D11DeviceContext* a_context, ID3D11RenderTargetView* a_target, double a_seconds);
	};

	inline constexpr std::uint32_t kHostApiVersion = 1;
	// skyshim_menuframework.dll の公開関数。
	inline constexpr const char* kHostApiExport = "SkyshimMenuHost";
	using GetHostApi_t = const HostApi* (*)();
}
