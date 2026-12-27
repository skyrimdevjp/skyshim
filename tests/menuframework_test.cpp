// src/menuframework の確認。ソフトウェアの描画(WARP)で実際に描き、SDK のヘッダーを使うプラグインの立場で、登録、入力、表示を調べる。戻り値 0 が合格。
// 引数: 1 = フォントのフォルダ、2 = 作業用のフォルダ(設定ファイルを書く)、3 = 例のプラグイン(menuframework_example.dll。隣のフォルダの menuframework_incompatible.dll も使う)、4 = 画像の出力先(省略可。BMP)、5 = 見た目(省略可。0 = Skyrim、1 = Modern、2 = Default)。
#include "SKSEMenuFramework.h"

#include "d3d11_state_snapshot.h"
#include "menuframework/host_api.h"
#include "menuframework/input_filter.h"
#include "menuframework/menu_settings.h"
#include "plugins/plugin_win.h"

#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <new>
#include <string>
#include <thread>
#include <vector>

using namespace skyshim::menuframework;
using Microsoft::WRL::ComPtr;

namespace skyshim { void RedirectUserDir(void*) {} }  // runtime.cpp にあるもの。ここでは要らない

// この試験のコード(ヘッダーの中の入力の処理も含む)が、メモリを確保した回数。
std::atomic<int> g_allocations{ 0 };
void* operator new(std::size_t a_size)
{
	++g_allocations;
	if (void* const p = std::malloc(a_size ? a_size : 1)) return p;
	throw std::bad_alloc();
}
void operator delete(void* a_memory) noexcept { std::free(a_memory); }
void operator delete(void* a_memory, std::size_t) noexcept { std::free(a_memory); }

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
			CD3D11_TEXTURE2D_DESC desc(DXGI_FORMAT_R8G8B8A8_UNORM, w, h, 1, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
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
	void __stdcall Nothing() {}

	// 描いている途中で登録するプラグイン(画面の側が鍵を持ったまま呼んでいれば、ここで止まる)。
	int g_reentrant = 0;
	void __stdcall Reentrant()
	{
		if (g_reentrant++ == 0) {
			SKSEMenuFramework::Internal::AddSectionItem("Test/Added while drawing", Nothing);
			SKSEMenuFramework::AddWindow(Nothing);
		}
	}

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
		// メニューで押した後、離したことが届かなかった(ウィンドウの切り替えなど)。閉じた後に押し直したら、離すまで全部ゲームのもの(押したままにしない)。
		menu = true;
		CHECK(send(3, Press::kDown));
		menu = false;
		CHECK(!send(3, Press::kDown) && !send(3, Press::kHeld) && !send(3, Press::kUp));
		// 同じことがメニューの中で起きても、1 回離せば終わる。
		menu = true;
		CHECK(send(3, Press::kDown) && send(3, Press::kDown) && send(3, Press::kUp));
		menu = false;
		CHECK(!send(3, Press::kHeld) && !send(3, Press::kUp));
	}

	// 入力の列。数の境目(ゲームの 1 回分は 20 まで。前の版は 32 を超えると、残りを調べずにゲームへ渡した)と、並びの組み合わせ。
	void TestSplitter()
	{
		struct Event { int id; Event* next; };
		InputSplitter<Event> splitter;
		const auto           patterns = std::initializer_list<bool (*)(int)>{ [](int) { return false; }, [](int) { return true; }, [](int i) { return i % 2 == 0; }, [](int i) { return i % 2 == 1; },
			[](int i) { return i % 5 < 3; }, [](int i) { return i == 0; }, [](int i) { return i >= 32; }, [](int i) { return i < 32; } };
		for (const int count : { 0, 1, 2, 19, 20, 21, 31, 32, 33, 64, 65, 200 }) for (const auto menu : patterns) {
			std::vector<Event> events(static_cast<std::size_t>(count));
			for (int i = 0; i < count; ++i) events[i] = { i, i + 1 < count ? &events[i + 1] : nullptr };
			Event* const     first = count ? &events[0] : nullptr;
			Event*           head = first;
			std::vector<int> routed, got, want;
			routed.reserve(256); got.reserve(256); want.reserve(256);
			for (int i = 0; i < count; ++i) if (!menu(i)) want.push_back(i);
			const bool whole = static_cast<int>(want.size()) == count;
			int        calls = 0;
			const int  allocations = g_allocations;
			splitter.Run(&head, [&](const Event& e) { routed.push_back(e.id); return menu(e.id) ? Route::kMenu : Route::kGame; }, [&](Event** a_list) {
				++calls;
				CHECK((a_list == &head) == whole);  // 抜くものが無ければ、渡された列をそのまま
				for (const Event* e = *a_list; e; e = e->next) got.push_back(e->id);
			});
			CHECK(calls == 1 && got == want && static_cast<int>(routed.size()) == count && head == first);
			for (int i = 0; i < count; ++i) CHECK(routed[i] == i && events[i].id == i && events[i].next == (i + 1 < count ? &events[i + 1] : nullptr));
			if (count <= 32) CHECK(g_allocations == allocations);
		}
		// 配った先が列を替える。先頭に足しても、途中に足しても、こちらの後始末で壊さない。配った先から、また配られてもよい。
		Event extra{ 100, nullptr }, front{ 101, nullptr }, e[5];
		for (int i = 0; i < 5; ++i) e[i] = { i, i < 4 ? &e[i + 1] : nullptr };
		Event*           head = &e[0];
		std::vector<int> got;
		splitter.Run(&head, [](const Event& a) { return a.id == 1 || a.id == 3 ? Route::kMenu : Route::kGame; }, [&](Event** a_list) {
			front.next = *a_list;
			*a_list = &front;
			extra.next = e[2].next;
			e[2].next = &extra;  // 0 → 2 → 100 → 4
			Event  inner[2]{ { 200, &inner[1] }, { 201, nullptr } };
			Event* innerHead = inner;
			splitter.Run(&innerHead, [](const Event& a) { return a.id == 201 ? Route::kMenu : Route::kGame; }, [&](Event** a_inner) { for (const Event* p = *a_inner; p; p = p->next) got.push_back(p->id); });
			CHECK(inner[0].next == &inner[1]);
			for (const Event* p = *a_list; p; p = p->next) got.push_back(p->id);
		});
		CHECK((got == std::vector<int>{ 200, 101, 0, 2, 100, 4 }) && head == &e[0]);
		CHECK(e[0].next == &e[1] && e[1].next == &e[2] && e[2].next == &extra && extra.next == &e[4] && e[3].next == &e[4]);

		// 40 個を 1 回で押し、離す。間に、開く前から押していたもの(0 番)が混じる。
		InputFilter        filter;
		bool               active = false;
		int                ups = 0;
		std::vector<Event> keys(40);
		const auto         send = [&](Press a_press) {
			for (int i = 0; i < 40; ++i) keys[i] = { i, i < 39 ? &keys[i + 1] : nullptr };
			Event*           first = &keys[0];
			std::vector<int> game;
			splitter.Run(&first, [&](const Event& a) { return filter.Button(static_cast<std::uint32_t>(a.id), a_press, active, [&](bool a_down) { ups += !a_down; return active && a.id != 0; }); },
				[&](Event** a_list) { for (const Event* p = *a_list; p; p = p->next) game.push_back(p->id); });
			return game;
		};
		active = true;
		CHECK(send(Press::kDown) == std::vector<int>{ 0 } && send(Press::kHeld).empty());
		active = false;
		CHECK(send(Press::kHeld) == std::vector<int>{ 0 } && send(Press::kUp) == std::vector<int>{ 0 } && ups == 39 && send(Press::kUp).size() == 40);
	}

	// a_run の中で起きた例外を受け止める。C++ のものと、Windows のもの(ほかの MOD が __try で受け止めることがある)。
	constexpr DWORD kWindowsError = 0xE0000001;
	template <class F>
	bool FailsCpp(F& a_run) { try { a_run(); } catch (int) { return true; } return false; }
	template <class F>
	bool FailsWindows(F& a_run) { __try { a_run(); } __except (GetExceptionCode() == kWindowsError ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { return true; } return false; }

	// 調べている途中や配っている途中で失敗しても、ゲームの列は元のつながりに戻り、次の回も普通に使える。
	void TestSplitterFailure()
	{
		struct Event { int id; Event* next; };
		struct List
		{
			Event e[6];
			List() { for (int i = 0; i < 6; ++i) e[i] = { i, After(i) }; }
			Event* After(int a_i) { return a_i < 5 ? &e[a_i + 1] : nullptr; }
			bool   Whole() { for (int i = 0; i < 6; ++i) if (e[i].next != After(i)) return false; return true; }
		};
		InputSplitter<Event> splitter;
		List                 list, inner;
		const auto           odd = [](const Event& a) { return a.id % 2 ? Route::kMenu : Route::kGame; };
		const auto           ids = [](Event* a_first) { int n = 0; for (const Event* p = a_first; p; p = p->next) n = n * 10 + p->id + 1; return n; };
		const int            allocations = g_allocations;
		for (const bool windows : { false, true }) {
			const auto fail = [windows] { if (windows) RaiseException(kWindowsError, 0, 0, nullptr); throw 1; };
			const auto fails = [windows](auto&& a_run) { return windows ? FailsWindows(a_run) : FailsCpp(a_run); };
			for (int i = 0; i < 50; ++i) {
				// 最後の 1 つを調べるとき(それまでに、つながりを替えている)。
				CHECK(fails([&] { Event* head = list.e; splitter.Run(&head, [&](const Event& a) { if (a.id == 5) fail(); return odd(a); }, [](Event**) {}); }) && list.Whole());
				// 配っているとき。
				CHECK(fails([&] { Event* head = list.e; splitter.Run(&head, odd, [&](Event** a_list) { CHECK(ids(*a_list) == 135); fail(); }); }) && list.Whole());
				// 配った先からまた配られ、内側だけが失敗した。外側の列は、配り終わるまで替えたまま。
				Event* head = list.e;
				splitter.Run(&head, odd, [&](Event** a_list) {
					CHECK(fails([&] { Event* first = inner.e; splitter.Run(&first, odd, [&](Event**) { fail(); }); }) && inner.Whole());
					CHECK(ids(*a_list) == 135);
				});
				CHECK(list.Whole());
			}
		}
		CHECK(g_allocations == allocations);  // 失敗した回の記録が、たまっていかない
	}

	// COM のオブジェクトの関数表を写して、a_indices 番目の関数だけを失敗させる。
	class Fault
	{
	public:
		Fault(IUnknown* a_object, std::initializer_list<int> a_indices) : _table(*reinterpret_cast<void***>(a_object), *reinterpret_cast<void***>(a_object) + 128), _object(reinterpret_cast<void***>(a_object)), _original(*_object)
		{
			for (const int i : a_indices) _table[static_cast<std::size_t>(i)] = reinterpret_cast<void*>(&Fail);
			*_object = _table.data();
		}
		~Fault() { *_object = _original; }
		Fault(const Fault&) = delete;
		Fault& operator=(const Fault&) = delete;

	private:
		static HRESULT __stdcall Fail() { return DXGI_ERROR_DEVICE_REMOVED; }  // x64 では、引数の数が違っても戻れる
		std::vector<void*> _table;
		void***            _object;
		void**             _original;
	};
	enum : int { kCreateBuffer = 3, kCreateTexture2D = 5, kCreateShaderResourceView = 7, kCreateVertexShader = 12, kCreatePixelShader = 15, kGetDeviceRemovedReason = 39, kMap = 14 };  // ID3D11Device と、ID3D11DeviceContext(Map)の並び

	int Count(const char* a_text)
	{
		int n = 0;
		for (auto at = g_logged.find(a_text); at != std::string::npos; at = g_logged.find(a_text, at + 1)) ++n;
		return n;
	}
}

int main(int argc, char** argv)
{
	if (argc < 4) { printf("usage: menuframework_test <fonts> <work folder> <example.dll> [images]\n"); return 2; }
	setvbuf(stdout, nullptr, _IONBF, 0);  // 途中で落ちても、そこまでの記録が残る
	const std::filesystem::path fonts = std::filesystem::absolute(argv[1]), work = std::filesystem::absolute(argv[2]), images = argc > 4 ? argv[4] : "";
	const auto                  save = [&](Screen& s, const char* a_name) { if (!images.empty()) s.Save(images / a_name); };
	TestSettings(work);
	TestFilter();
	TestSplitter();
	TestSplitterFailure();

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

	// 描画の状態が、全部元に戻る(付いている物も、使われていない所も)。描く先と同じ画像が、テクスチャの 0 番に付いていた場合も。
	{
		BoundState                       state(d.Get());
		ComPtr<ID3D11ShaderResourceView> self;
		CHECK(SUCCEEDED(d->CreateShaderResourceView(s.texture.Get(), nullptr, &self)) && state.ready);
		if (g_failed) return 1;
		for (auto* const first : { static_cast<ID3D11ShaderResourceView*>(nullptr), self.Get() }) for (const UINT rects : { 0u, 1u, 16u }) {
			state.Bind(c.Get(), first, rects);
			state.buffer->AddRef();
			const auto          references = state.buffer->Release();
			const StateSnapshot before(c.Get());
			s.Frame();
			const StateSnapshot after(c.Get());
			CHECK(before.bound() > 40 && after.Same(before));
			state.buffer->AddRef();
			CHECK(state.buffer->Release() == references && s.Drawn() > 1000);
		}
		c->ClearState();
		const StateSnapshot before(c.Get());
		s.Frame();
		CHECK(StateSnapshot(c.Get()).Same(before));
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

	// 描けないとき。入力と時間を取り続けず、閉じる。直れば、また開ける。
	{
		constexpr const char* kClosed = "the menu was closed";
		const auto            open = [&] { const bool ok = g_host->Key(kF1, true); g_host->Key(kF1, false); return ok && g_host->IsActive(); };
		const auto            works = [&](Screen& a_screen) { a_screen.Frame(3); return g_host->IsActive() && a_screen.Drawn() > 1000; };
		const auto            lost = [&](Screen& a_screen) {  // 閉じて、入力がゲームに戻り、間を置いた後は開けて、描ける
			const bool closed = !g_host->IsActive() && !g_host->Key(kF1, true) && !g_host->Key(kA, true) && !g_window->IsOpen;
			a_screen.Frame();
			const bool clean = a_screen.Drawn() == 0;
			g_time += 10.0;
			a_screen.Frame();
			return closed && clean && open() && works(a_screen);
		};
		const auto                  references = [](const ComPtr<ID3D11Device>& a_device) { a_device->AddRef(); return a_device->Release(); };
		ComPtr<ID3D11Device>        d3;
		ComPtr<ID3D11DeviceContext> c3;
		CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d3, nullptr, &c3)));
		Screen t(d3.Get(), c3.Get(), 800, 600);
		if (!g_host->IsActive()) CHECK(open());
		CHECK(works(t) && Count(kClosed) == 0);
		g_window->IsOpen = true;

		// 描く先が無いフレームが少し続くだけなら(画面の作り直しなど)、待つ。
		for (int i = 0; i < 30; ++i) g_host->Render(d3.Get(), c3.Get(), nullptr, g_time += 1.0 / 60.0);
		CHECK(works(t) && Count(kClosed) == 0);
		// 1 秒を超えたら、閉じる。
		for (int i = 0; i < 90; ++i) g_host->Render(d3.Get(), c3.Get(), nullptr, g_time += 1.0 / 60.0);
		CHECK(Count(kClosed) == 1 && lost(t));

		// 装置が失われた(書き込みが失敗する)。待たずに閉じる。状態も元に戻っている。
		{
			const StateSnapshot before(c3.Get());
			const Fault         device(d3.Get(), { kGetDeviceRemovedReason }), context(c3.Get(), { kMap });
			t.Frame();
			CHECK(Count("the display device was lost") == 1 && !g_host->IsActive());
			CHECK(!g_host->Key(kF1, true));  // 間を置くまでは、開かない
			CHECK(StateSnapshot(c3.Get()).Same(before));
		}
		CHECK(lost(t));

		// 直ってから 1 分描けたら、数え直す(長く遊ぶ間の、まれな失敗を足していって止めない)。
		g_time += 60.0;
		const auto held = references(d3);
		t.Frame();
		CHECK(g_host->IsActive() && references(d3) == held - 1);  // 失敗した装置として覚えるのもやめる
		for (int i = 0; i < 90; ++i) g_host->Render(d3.Get(), c3.Get(), nullptr, g_time += 1.0 / 60.0);
		CHECK(Count("there is no render target; 1 of 5") == 2 && lost(t));

		// 作り直しの途中の失敗。頂点シェーダーはできて、ピクセルシェーダーができない(前の版は、できたものとして描き続けた)。
		CHECK(open() == false);  // F1 で閉じる
		t.Frame();
		ComPtr<ID3D11Device>        d4;
		ComPtr<ID3D11DeviceContext> c4;
		CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d4, nullptr, &c4)));
		Screen u(d4.Get(), c4.Get(), 800, 600);
		{
			const Fault device(d4.Get(), { kCreatePixelShader });
			CHECK(open());
			u.Frame();
			CHECK(Count("the drawing cannot be prepared") == 1 && !g_host->IsActive());
		}
		CHECK(lost(u));

		// 文字のテクスチャが作れない。すぐ直れば、開いたまま続ける。直らなければ、閉じる。どちらでも、後始末で落ちない。
		const auto reset = [&](Screen& a_screen) { CHECK(!open()); a_screen.Frame(); };
		reset(u);
		ComPtr<ID3D11Device>        d5;
		ComPtr<ID3D11DeviceContext> c5;
		CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d5, nullptr, &c5)));
		Screen v(d5.Get(), c5.Get(), 800, 600);
		for (const int broken : { kCreateTexture2D, kCreateShaderResourceView }) {
			const int before = Count(kClosed);
			CHECK(open());
			{
				const Fault device(d5.Get(), { broken });
				v.Frame(10);
				CHECK(g_host->IsActive());
			}
			CHECK(works(v) && Count(kClosed) == before);
			reset(v);
			u.Frame();  // 別の装置に替えて、テクスチャを捨てさせる
			CHECK(open());
			{
				const Fault device(d5.Get(), { broken });
				v.Frame(90);
				CHECK(!g_host->IsActive() && Count(kClosed) == before + 1);
			}
			CHECK(lost(v));
			reset(v);
			u.Frame();
		}

		// 直らない装置。プラグインがウィンドウを開き直し続けても、決まった回数で終わり、記録も増え続けない。
		{
			const int   before = Count(kClosed);
			const auto  unheld = references(d5);
			const Fault device(d5.Get(), { kCreateVertexShader });
			for (int i = 0; i < 3000; ++i) { g_window->IsOpen = true; v.Frame(); }
			CHECK(references(d5) == unheld + 1);  // 覚えている間は、解放させない(同じアドレスに、別の装置を作らせない)
			CHECK(Count(kClosed) == before + 5 && Count("it stays off") == 1);
			CHECK(!g_host->IsActive() && !g_host->Key(kF1, true) && !g_host->Key(kA, true));
		}
		v.Frame(600);
		CHECK(!g_host->IsActive() && !g_host->Key(kF1, true));
		// 装置が作り直されたら、また開ける。
		g_window->IsOpen = false;
		t.Frame();
		CHECK(open() && works(t));
		reset(t);
		// 直らない装置が解放され、その後で作り直された。前と同じアドレスになっても、別の装置として扱い、また開ける。
		for (int i = 0; i < 5; ++i) {
			const auto make = [] {
				ComPtr<ID3D11Device>        device;
				ComPtr<ID3D11DeviceContext> context;
				CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)));
				return Screen(device.Get(), context.Get(), 800, 600);
			};
			const void* old = nullptr;
			{
				Screen      broken = make();
				const Fault device(broken.d.Get(), { kCreateVertexShader });
				for (int n = 0; n < 600; ++n) { g_window->IsOpen = true; broken.Frame(); }
				CHECK(!g_host->IsActive());
				old = broken.d.Get();
			}
			g_window->IsOpen = false;
			Screen fresh = make();
			CHECK(fresh.d.Get() != old);
			fresh.Frame();
			CHECK(open() && works(fresh));
			reset(fresh);
		}
		t.Frame();

		// 描画が止まっている間の入力は、際限なくためない。捨てたときに、押したままにしない。
		CHECK(open());
		t.Frame();
		g_host->Key(kShift, true);
		t.Frame();
		CHECK(ImGui::GetIO().KeyShift);
		for (int i = 0; i < 100000; ++i) g_host->MouseMove(1.0f, 0.0f);
		t.Frame(2);
		CHECK(!ImGui::GetIO().KeyShift);
		g_host->Key(kShift, false);
		reset(t);
	}

	// 登録と、DLL の寿命。
	{
		const auto load = [](const std::filesystem::path& a_file) {
			const HMODULE module = LoadLibraryW(a_file.c_str());
			const auto    start = module ? reinterpret_cast<bool (*)(const void*)>(GetProcAddress(module, "SKSEPlugin_Load")) : nullptr;
			CHECK(start && start(nullptr));
			return module;
		};
		// 登録した後に、読み込みが失敗したことにして解放する。関数は、まだ呼べる。
		const HMODULE good = load(example);
		CHECK(FreeLibrary(good) && GetModuleHandleW(example.filename().c_str()) == good && Count("menuframework_example.dll is not shown") == 0);
		// 版の番号は同じで、設定が違う ImGui でビルドしたプラグイン。断り、DLL は持ち続けない。ウィンドウは、開こうとしても何も起きない。
		const auto bad = example.parent_path().parent_path() / "menuframework_incompatible" / "menuframework_incompatible.dll";
		const HMODULE other = load(bad);
		CHECK(Count("menuframework_incompatible.dll is not shown (it was built with another version or configuration of ImGui)") == 1);  // 5 つ登録しても、記録は 1 回
		CHECK(FreeLibrary(other) && !GetModuleHandleW(bad.filename().c_str()));
		// SDK のヘッダーを使っていない DLL の関数と、DLL に無い関数。
		const auto stranger = reinterpret_cast<SKSEMenuFramework::Model::RenderFunction>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetTickCount"));
		auto* const refused = SKSEMenuFramework::AddWindow(stranger);
		CHECK(refused && Count("was not built with the headers") == 1);
		refused->IsOpen = true;
		CHECK(!g_host->IsActive());
		void* const loose = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
		SKSEMenuFramework::AddSectionItem("Loose", reinterpret_cast<SKSEMenuFramework::Model::RenderFunction>(loose));
		CHECK(Count("its function is not in a DLL") == 1);
		VirtualFree(loose, 0, MEM_RELEASE);
		SKSEMenuFramework::AddSectionItem("Empty", nullptr);
		CHECK(Count("Test/Empty has no function") == 1);
	}

	// 描いている間に、ほかのスレッドから登録と入力が続く。描いているプラグインも登録する。止まらず、壊れず、全部が登録される。
	{
		auto* const again = SKSEMenuFramework::AddWindow(Reentrant);
		again->IsOpen = true;
		std::atomic<bool> stop{ false };
		std::thread       adding([&] {
			for (int i = 0; i < 2000; ++i) {
				SKSEMenuFramework::Internal::AddSectionItem(("Race/" + std::to_string(i % 500)).c_str(), i % 2 ? Nothing : Page2);
				if (i % 20 == 0) SKSEMenuFramework::AddWindow(Nothing)->IsOpen = true;
			}
		});
		std::thread typing([&] {
			for (int i = 0; !stop; ++i) {
				g_host->Key(kB, true); g_host->MouseMove(1.0f, i % 2 ? 1.0f : -1.0f); g_host->MouseWheel(-1.0f); g_host->Key(kB, false);
				if (i % 64 == 0) std::this_thread::yield();
			}
		});
		s.Frame();
		CHECK(g_host->Key(kF1, true)); g_host->Key(kF1, false);
		s.Frame(120);
		adding.join();
		stop = true;
		typing.join();
		s.Frame(3);
		CHECK(g_reentrant > 100 && g_host->IsActive() && s.Drawn() > 1000);
		CHECK(Count("not shown") == 3);
	}
	CHECK(g_logged.find("not found") == std::string::npos);

	printf(g_failed ? "FAILED: %d\n" : "PASS\n", g_failed);
	return g_failed ? 1 : 0;
}
