// src/menuframework の確認。ソフトウェアの描画(WARP)で実際に描き、SDK のヘッダーを使うプラグインの立場で、登録、入力、表示を調べる。戻り値 0 が合格。
// 引数: 1 = フォントのフォルダ、2 = 作業用のフォルダ(設定ファイルを書く)、3 = 例のプラグイン(menuframework_example.dll)、4 = 画像の出力先(省略可。BMP)、5 = 見た目(省略可。0 = Skyrim、1 = Modern、2 = Default)。
#include "SKSEMenuFramework.h"

#include "menuframework/host_api.h"
#include "menuframework/input_filter.h"
#include "menuframework/menu_settings.h"
#include "plugins/plugin_win.h"

#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace skyshim::menuframework;
using Microsoft::WRL::ComPtr;

namespace skyshim { void RedirectUserDir(void*) {} }  // runtime.cpp にあるもの。ここでは要らない

namespace
{
	int g_failed = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++g_failed; } } while (0)

	std::string g_logged;
	void Log(const char* a_format, ...)
	{
		char    text[1024];
		va_list args;
		va_start(args, a_format);
		vsnprintf(text, sizeof(text), a_format, args);
		va_end(args);
		g_logged += std::string(text) + "\n";
		printf("  %s\n", text);
	}

	const HostApi* g_host = nullptr;
	double         g_time = 100.0;

	struct Screen
	{
		ComPtr<ID3D11Device>           d;
		ComPtr<ID3D11DeviceContext>    c;
		ComPtr<ID3D11Texture2D>        texture, copy;
		ComPtr<ID3D11RenderTargetView> view;
		UINT                           w, h;
		Screen(ID3D11Device* a_d, ID3D11DeviceContext* a_c, UINT a_w, UINT a_h) : d(a_d), c(a_c), w(a_w), h(a_h)
		{
			CD3D11_TEXTURE2D_DESC desc(DXGI_FORMAT_R8G8B8A8_UNORM, w, h, 1, 1, D3D11_BIND_RENDER_TARGET);
			d->CreateTexture2D(&desc, nullptr, &texture);
			d->CreateRenderTargetView(texture.Get(), nullptr, &view);
			desc.BindFlags = 0; desc.Usage = D3D11_USAGE_STAGING; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			d->CreateTexture2D(&desc, nullptr, &copy);
		}
		void Frame(int a_count = 1)
		{
			for (int i = 0; i < a_count; ++i) {
				const float back[]{ 0.2f, 0.35f, 0.5f, 1.0f };
				c->ClearRenderTargetView(view.Get(), back);
				g_host->Render(d.Get(), c.Get(), view.Get(), g_time += 1.0 / 60.0);
			}
		}
		std::vector<std::uint32_t> Pixels()
		{
			std::vector<std::uint32_t> out(std::size_t{ w } * h);
			c->CopyResource(copy.Get(), texture.Get());
			D3D11_MAPPED_SUBRESOURCE m{};
			c->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &m);
			for (UINT y = 0; y < h; ++y) memcpy(&out[std::size_t{ y } * w], static_cast<const char*>(m.pData) + y * m.RowPitch, w * 4);
			c->Unmap(copy.Get(), 0);
			return out;
		}
		std::size_t Drawn()  // 背景と違う画素の数
		{
			std::size_t n = 0;
			const auto  p = Pixels();
			for (const auto v : p) n += v != p[0];
			return n;
		}
		void Save(const std::filesystem::path& a_file)
		{
			auto p = Pixels();
			for (auto& v : p) v = (v & 0xFF00FF00) | (v & 0xFF) << 16 | (v >> 16 & 0xFF);
			const BITMAPINFOHEADER info{ sizeof(info), static_cast<LONG>(w), -static_cast<LONG>(h), 1, 32, BI_RGB, w * h * 4, 0, 0, 0, 0 };
			const BITMAPFILEHEADER head{ 0x4D42, static_cast<DWORD>(sizeof(head) + sizeof(info) + w * h * 4), 0, 0, sizeof(head) + sizeof(info) };
			std::ofstream(a_file, std::ios::binary).write(reinterpret_cast<const char*>(&head), sizeof(head)).write(reinterpret_cast<const char*>(&info), sizeof(info)).write(reinterpret_cast<const char*>(p.data()), w * h * 4);
		}
	};

	// ---- プラグイン ----

	struct Rect { ImVec2 min, max; } g_button, g_input;
	int  g_page = 0, g_page2 = 0, g_broken = 0, g_clicks = 0, g_windowFrames = 0;
	char g_text[64] = "";
	bool g_icons = false;
	MENU_WINDOW g_window = nullptr;

	Rect LastItem() { return { ImGui::GetItemRectMin(), ImGui::GetItemRectMax() }; }

	void __stdcall Page()
	{
		++g_page;
		if (ImGui::Button("Press")) ++g_clicks;
		g_button = LastItem();
		ImGui::InputText("Text", g_text, sizeof(g_text));
		g_input = LastItem();
		ImFont* const before = ImGui::GetFont();
		FontAwesome::PushSolid();
		g_icons = ImGui::GetFont()->IsGlyphInFont(0xf0e9) && ImGui::GetFont()->IsGlyphInFont(L'A') && ImGui::GetFont()->IsGlyphInFont(0x3042);
		ImGui::TextUnformatted((FontAwesome::UnicodeToUtf8(0xf0e9) + " Umbrella").c_str());
		FontAwesome::Pop();
		FontAwesome::PushRegular();
		g_icons &= ImGui::GetFont()->IsGlyphInFont(0xf06e);
		FontAwesome::Pop();
		FontAwesome::PushBrands();
		g_icons &= ImGui::GetFont()->IsGlyphInFont(0xf2b4);
		FontAwesome::Pop();
		g_icons &= ImGui::GetFont() == before;
	}

	void __stdcall Page2() { ++g_page2; ImGui::TextUnformatted("second"); }

	// 後始末をしないプラグイン。
	void __stdcall Broken()
	{
		++g_broken;
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0, 0, 1));
		ImGui::PushID("left");
		FontAwesome::PushSolid();
		ImGui::BeginChild("open", { 100, 50 });
		ImGui::Indent();
		if (ImGui::BeginTable("t", 2)) ImGui::TableNextColumn();
	}

	void __stdcall WindowPage()
	{
		++g_windowFrames;
		ImGui::SetNextWindowPos({ 20, 20 }, ImGuiCond_Always);
		ImGui::Begin("Own window");
		ImGui::TextUnformatted("hello");
		ImGui::End();
	}

	// ---- 入力 ----

	void Tap(Screen& s, std::uint32_t a_key) { g_host->Key(a_key, true); s.Frame(2); g_host->Key(a_key, false); s.Frame(2); }
	void Move(Screen& s, float a_x, float a_y)
	{
		const auto at = ImGui::GetIO().MousePos;
		g_host->MouseMove(a_x - at.x, a_y - at.y);
		s.Frame(2);
	}
	void Click(Screen& s, float a_x, float a_y)
	{
		Move(s, a_x, a_y);
		g_host->MouseButton(0, true); s.Frame(2);
		g_host->MouseButton(0, false); s.Frame(2);
	}
	void Click(Screen& s, const Rect& r) { Click(s, (r.min.x + r.max.x) * 0.5f, (r.min.y + r.max.y) * 0.5f); }

	// 左の一覧を上から 1 行ずつ押して、a_count が増える行を探す。節の行は、押すたびに開閉するので、2 回まで試す。
	bool Select(Screen& s, const int& a_count)
	{
		for (int i = 0; i < 24; ++i) {
			const int before = a_count;
			Click(s, s.w * 0.2f + 70, s.h * (0.2236f + 0.0208f * static_cast<float>(i % 12)));
			if (a_count > before) return true;
		}
		return false;
	}

	void TestSettings(const std::filesystem::path& a_dir)
	{
		CHECK(KeyFromName("f1") == 0x3B && KeyFromName("F12") == 0x58 && KeyFromName("a") == 0x1E && KeyFromName("M") == 0x32 && KeyFromName("0") == 0x0B);
		CHECK(KeyFromName("Insert") == 0xD2 && KeyFromName("0xD2") == 0xD2 && KeyFromName("0x") == 0 && KeyFromName("0x1FF") == 0 && KeyFromName("banana") == 0 && KeyFromName("") == 0);
		std::vector<std::string> warnings;
		auto s = ReadMenuSettings(a_dir / "none.ini", warnings);
		CHECK(s.toggleKey == 0x3B && s.freezeTime && s.blur && s.style == Style::kSkyrim && s.fontSize == 20.0f && warnings.empty());
		const auto file = a_dir / "menu_test.ini";
		std::ofstream(file) << "[General]\n\nToggleKey = insert\nFreezeTimeOnMenu = false\nBlurBackgroundOnMenu = false\n;MenuStyle = Skyrim\nMenuStyle = Modern\nFontSize = 24\n";
		s = ReadMenuSettings(file, warnings);
		CHECK(s.toggleKey == 0xD2 && !s.freezeTime && !s.blur && s.style == Style::kModern && s.fontSize == 24.0f && warnings.empty());
		std::ofstream(file) << "[General]\nToggleKey = nokey\nMenuStyle = pink\nFontSize = 9999\n";
		s = ReadMenuSettings(file, warnings);
		CHECK(s.toggleKey == 0x3B && s.style == Style::kSkyrim && s.fontSize == 60.0f && warnings.size() == 3);
		// 元の SDK に付いている設定ファイルと、配るファイルは、どちらも既定値と同じ意味。
		for (const auto* const name : { "third_party/SKSE-Menu-Framework-SDK-MIT/SKSEMenuFramework.ini", "sdk/menuframework/SkyshimMenuFramework.ini" }) {
			CHECK(std::filesystem::exists(name));
			s = ReadMenuSettings(name, warnings);
			CHECK(s.toggleKey == 0x3B && s.freezeTime && s.blur && s.style == Style::kSkyrim && s.fontSize == 20.0f && warnings.empty());
		}
	}

	void TestFilter()
	{
		InputFilter f;
		bool        menu = false;  // メニューが受け取るか
		int         downs = 0, ups = 0;
		const auto  take = [&](bool a_down) { ++(a_down ? downs : ups); return menu; };
		const auto  send = [&](std::uint32_t a_id, Press a_press) { return f.Button(a_id, a_press, menu, take) == Route::kMenu; };
		// 閉じている間は、全部ゲームへ。
		CHECK(!send(1, Press::kDown) && !send(1, Press::kHeld));
		menu = true;
		// 開く前から押していたキー: 押し続けは止め、離したことはゲームへ伝える(メニューには伝えない)。
		CHECK(send(1, Press::kHeld) && !send(1, Press::kUp) && ups == 0);
		// メニューで押したキーは、閉じた後も、離すまでメニューのもの。
		CHECK(send(2, Press::kDown) && send(2, Press::kHeld));
		menu = false;
		CHECK(send(2, Press::kHeld) && send(2, Press::kUp) && ups == 1);
		// 離した後は、普通に戻る。
		CHECK(!send(2, Press::kDown) && !send(2, Press::kHeld) && !send(2, Press::kUp));
		CHECK(downs == 3 && ups == 1);
	}
}

int main(int argc, char** argv)
{
	if (argc < 4) { printf("usage: menuframework_test <fonts> <work folder> <example.dll> [images]\n"); return 2; }
	const std::filesystem::path fonts = std::filesystem::absolute(argv[1]), work = std::filesystem::absolute(argv[2]), images = argc > 4 ? argv[4] : "";
	const auto                  save = [&](Screen& s, const char* a_name) { if (!images.empty()) s.Save(images / a_name); };
	TestSettings(work);
	TestFilter();

	// 使うプラグインの検出。
	namespace win = skyshim::plugins::win;
	const auto example = std::filesystem::absolute(argv[3]);
	wchar_t    self[MAX_PATH]{};
	GetModuleFileNameW(nullptr, self, MAX_PATH);
	const auto dll = std::filesystem::path(self).parent_path() / "skyshim_menuframework.dll";
	CHECK(win::ImportsDll(example.wstring(), "skyshim_menuframework.dll") && win::ImportsDll(example.wstring(), "SKYSHIM_MenuFramework.dll"));
	CHECK(!win::ImportsDll(dll.wstring(), "skyshim_menuframework.dll") && win::ImportsDll(dll.wstring(), "kernel32.dll"));
	CHECK(!win::ImportsDll((work / "none.dll").wstring(), "kernel32.dll") && !win::ImportsDll((work / "menu_test.ini").wstring(), "kernel32.dll"));

	const auto get = reinterpret_cast<GetHostApi_t>(GetProcAddress(GetModuleHandleW(L"skyshim_menuframework.dll"), kHostApiExport));
	CHECK(get && get()->version == kHostApiVersion);
	if (!get) return 1;
	g_host = get();
	const auto layout = work / "menu_layout.ini";
	std::filesystem::remove(layout);
	const auto   fontDir = fonts.wstring(), layoutFile = layout.wstring();
	HostSettings settings;
	settings.fontDir = fontDir.c_str();
	settings.layoutFile = layoutFile.c_str();
	settings.log = &Log;
	if (argc > 5) settings.style = static_cast<Style>(std::atoi(argv[5]));
	g_host->Configure(settings);

	ComPtr<ID3D11Device>        d;
	ComPtr<ID3D11DeviceContext> c;
	CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, nullptr, &c)));
	if (g_failed) return 1;
	Screen s(d.Get(), c.Get(), 1280, 720);

	constexpr std::uint32_t kF1 = 0x3B, kEsc = 0x01, kShift = 0x2A, kA = 0x1E, kB = 0x30, kBackspace = 0x0E;

	// 使うプラグインが無ければ、キーはゲームのもの。準備もしない。
	CHECK(!g_host->Key(kF1, true) && !g_host->Key(kF1, false) && !g_host->IsActive());
	s.Frame(2);
	CHECK(s.Drawn() == 0 && !ImGui::GetCurrentContext());

	SKSEMenuFramework::SetSection("Test");
	SKSEMenuFramework::AddSectionItem("First", Page);
	SKSEMenuFramework::AddSectionItem("Group/Second", Page2);
	SKSEMenuFramework::AddSectionItem("Broken", Broken);
	g_window = SKSEMenuFramework::AddWindow(WindowPage);
	CHECK(g_window && !g_window->IsOpen);

	// 閉じている間は、ほかのキーを取らず、何も描かない。
	CHECK(!g_host->Key(kA, true) && !g_host->Key(kA, false));
	s.Frame();
	CHECK(s.Drawn() == 0);

	// 開く。
	CHECK(g_host->Key(kF1, true) && g_host->IsActive());
	g_host->Key(kF1, false);
	s.Frame(3);
	CHECK(s.Drawn() > 1280 * 720 / 4 && g_page == 0);
	CHECK(ImGui::GetStyle().WindowBorderSize == 1.0f && ImGui::GetStyle().FrameBorderSize == (settings.style == Style::kSkyrim ? 1.0f : 0.0f) && ImGui::GetStyle().MouseCursorScale >= 1.0f && ImGui::GetStyle().InputTextCursorSize >= 1.0f);
	CHECK(ImGui::GetIO().DisplaySize.x == 1280 && ImGui::GetStyle().FontScaleMain == 720.0f / 1080.0f);
	save(s, "menu_open.bmp");

	// キーボードだけでの選択: ↓(節)、Enter で開く、↓ を 3 回(3 番目の項目)、Enter。
	for (const std::uint32_t key : { 0xD0, 0x1C, 0xD0, 0xD0, 0xD0, 0x1C }) Tap(s, key);
	CHECK(g_broken > 0 && g_page == 0 && g_page2 == 0 && ImGui::GetIO().NavVisible);
	Tap(s, 0xCD);  // → で、ページの側へ移る
	save(s, "menu_keyboard.bmp");

	// マウスで選んで、押す。
	CHECK(Select(s, g_page));
	Click(s, g_button);
	CHECK(g_clicks == 1 && g_icons);

	// 文字の入力。Shift も効く。Esc は、入力欄を抜けるだけで、メニューは閉じない。
	Click(s, g_input);
	CHECK(ImGui::GetIO().WantTextInput);
	Tap(s, kA);
	CHECK(g_host->Key(kShift, true));
	Tap(s, kB);
	g_host->Key(kShift, false);
	Tap(s, kA); Tap(s, kA); Tap(s, kBackspace);
	CHECK(strcmp(g_text, "aBa") == 0);
	save(s, "menu_page.bmp");
	Tap(s, kEsc);
	CHECK(g_host->IsActive() && !ImGui::GetIO().WantTextInput);

	// 検索: 合う項目だけが出る。
	Click(s, s.w * 0.2f + 100, s.h * 0.193f);
	CHECK(ImGui::GetIO().WantTextInput);
	for (const std::uint32_t key : { 0x1F, 0x12, 0x2E }) Tap(s, key);  // sec
	save(s, "menu_search.bmp");
	CHECK(Select(s, g_page2));
	Click(s, s.w * 0.2f + 100, s.h * 0.193f);
	for (int i = 0; i < 6; ++i) Tap(s, kBackspace);
	Tap(s, 0x1C);

	// 後始末をしないプラグインの後も、ほかの表示が壊れない。
	CHECK(Select(s, g_broken));
	const int broken = g_broken;
	s.Frame(5);
	CHECK(g_broken == broken + 5 && ImGui::GetCurrentContext() && g_host->IsActive());
	save(s, "menu_broken.bmp");
	const auto noted = g_logged.find("Broken: ");
	CHECK(noted != std::string::npos && g_logged.find("Broken: ", noted + 1) == std::string::npos);
	CHECK(Select(s, g_page));
	Click(s, g_button);
	CHECK(g_clicks == 2);

	// 閉じる。押したままの Shift を、次に開いたときに持ち越さない。閉じるときに、配置を保存する。
	g_host->Key(kShift, true);
	s.Frame();
	CHECK(ImGui::GetIO().KeyShift);
	Tap(s, kEsc);
	CHECK(!g_host->IsActive() && s.Drawn() == 0 && !g_host->Key(kA, true));
	CHECK(std::filesystem::exists(layout) && std::filesystem::file_size(layout) > 20);
	Tap(s, kF1);
	CHECK(g_host->IsActive() && !ImGui::GetIO().KeyShift);
	Tap(s, kF1);
	CHECK(!g_host->IsActive());

	// プラグインのウィンドウ。メニューを開かなくても出る。Esc で閉じる。
	g_window->IsOpen = true;
	CHECK(g_host->IsActive());
	s.Frame(3);
	CHECK(g_windowFrames == 3 && s.Drawn() > 1000);
	CHECK(g_host->Key(kA, true));
	Tap(s, kEsc);
	CHECK(!g_window->IsOpen && !g_host->IsActive());

	Tap(s, kF1);

	// 描画の状態が元に戻る。
	{
		ComPtr<ID3D11BlendState>      blend, blend1;
		ComPtr<ID3D11RasterizerState> raster, raster1;
		CD3D11_BLEND_DESC             blendDesc{ CD3D11_DEFAULT{} };
		blendDesc.IndependentBlendEnable = TRUE;
		d->CreateBlendState(&blendDesc, &blend);
		CD3D11_RASTERIZER_DESC rasterDesc{ CD3D11_DEFAULT{} };
		rasterDesc.ScissorEnable = TRUE;
		d->CreateRasterizerState(&rasterDesc, &raster);
		Screen               other(d.Get(), c.Get(), 64, 64);
		const D3D11_VIEWPORT port{ 1, 2, 30, 40, 0, 1 };
		const D3D11_RECT     scissor{ 3, 4, 5, 6 };
		const float          factor[4]{ 0.1f, 0.2f, 0.3f, 0.4f };
		c->OMSetRenderTargets(1, other.view.GetAddressOf(), nullptr);
		c->OMSetBlendState(blend.Get(), factor, 0x1234);
		c->RSSetState(raster.Get());
		c->RSSetViewports(1, &port);
		c->RSSetScissorRects(1, &scissor);
		c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
		s.Frame();
		ComPtr<ID3D11RenderTargetView> view1;
		float                          factor1[4]{};
		UINT                           mask = 0, ports = 1, rects = 1;
		D3D11_VIEWPORT                 port1{};
		D3D11_RECT                     scissor1{};
		D3D11_PRIMITIVE_TOPOLOGY       topology{};
		ComPtr<ID3D11VertexShader>     vs;
		c->OMGetRenderTargets(1, &view1, nullptr);
		c->OMGetBlendState(&blend1, factor1, &mask);
		c->RSGetState(&raster1);
		c->RSGetViewports(&ports, &port1);
		c->RSGetScissorRects(&rects, &scissor1);
		c->IAGetPrimitiveTopology(&topology);
		c->VSGetShader(&vs, nullptr, nullptr);
		CHECK(s.Drawn() > 1000 && view1 == other.view && blend1 == blend && mask == 0x1234 && memcmp(factor, factor1, sizeof(factor)) == 0 && raster1 == raster);
		CHECK(ports == 1 && memcmp(&port, &port1, sizeof(port)) == 0 && rects == 1 && memcmp(&scissor, &scissor1, sizeof(scissor)) == 0 && topology == D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP && !vs);
	}

	// 画面の大きさと、装置が変わる。
	{
		Screen big(d.Get(), c.Get(), 1920, 1080);
		big.Frame(3);
		CHECK(ImGui::GetIO().DisplaySize.x == 1920 && ImGui::GetStyle().FontScaleMain == 1.0f && big.Drawn() > 1000);
		CHECK(Select(big, g_page));
		save(big, "menu_1080.bmp");
		ComPtr<ID3D11Device>        d2;
		ComPtr<ID3D11DeviceContext> c2;
		CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d2, nullptr, &c2)));
		Screen second(d2.Get(), c2.Get(), 1920, 1080);
		second.Frame(3);
		CHECK(second.Drawn() == big.Drawn());
	}

	// 別の版の ImGui でビルドしたプラグイン(SDK のヘッダーが nullptr を渡す)は、出さずに、記録だけ残す。
	SKSEMenuFramework::Internal::AddSectionItem("Old plugin/Page", nullptr);
	CHECK(g_logged.find("Old plugin/Page is not shown") != std::string::npos);
	CHECK(g_logged.find("not found") == std::string::npos);

	printf(g_failed ? "FAILED: %d\n" : "PASS\n", g_failed);
	return g_failed ? 1 : 0;
}
