// src/displaytweaks の、ゲームに依存しない部分の確認(設定、メニューの制限、待ち、画面の作成、ウィンドウの割り込み)。戻り値 0 が合格。
// 引数に ini のパスを渡すと、読んだ主な値を表示する。
#include "displaytweaks/frame_limiter.h"
#include "displaytweaks/menu_limits.h"
#include "displaytweaks/settings.h"
#include "displaytweaks/swap_chain.h"
#include "displaytweaks/window_hook.h"

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace skyshim::displaytweaks;

namespace
{
	int g_failed = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++g_failed; } } while (0)

	std::int64_t Now() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }

	void SettingsTest()
	{
		// 項目が無いときは、0.5.12 の既定値(0.5.25 を空の ini で動かしたときと同じ)。
		const auto d = ReadSettings({}, {});
		CHECK(!d.fullscreen && d.borderless && d.vsync && d.vsyncInterval == 1 && !d.tearing && d.swapEffect == -1 && d.scalingMode == -1);
		CHECK(d.maxRefreshRate == 0 && d.gameLimit == -1.0f && !d.HasLimits() && d.width == -1 && !d.lockCursor && !d.disableGhosting && d.adjustGameSettings);
		CHECK(d.loadingExtra == 0 && d.loadingExtraPostLoad == 4);

		IniPair ini;
		Ini     prefs;
		prefs.Parse("[Display]\r\nbFull Screen=1\r\nbBorderless=0\r\niSize W=1920\r\niSize H=1080\r\n");
		CHECK(ReadSettings(ini, prefs).fullscreen && !ReadSettings(ini, prefs).borderless);
		ini.main.Parse("\xEF\xBB\xBF# c\n[render]\nFULLSCREEN = false\nBorderless=true\nVSyncPresentInterval=9\nSwapEffect=Flip_Sequential\nFramerateLimit=59.94\nUIFramerateLimitMap=-1\nUIFramerateLimitMapVSyncOff=false\n"
			"UIFramerateLimitInventory=30\nResolution=1280x720\nResolutionScale=0.5\nBorderlessUpscale=true\nEnableVSync=maybe\n#EnableTearing=true\n[Window]\nLockCursor=true\nOffsetX=-5\n");
		ini.custom.Parse("[Render]\nFramerateLimit=120");
		const auto s = ReadSettings(ini, prefs);
		CHECK(!s.fullscreen && s.borderless && s.upscale && s.vsync && s.vsyncInterval == 4 && s.swapEffect == 2 && !s.tearing);
		CHECK(s.gameLimit == 120.0f && s.HasLimits() && s.width == 640 && s.height == 360 && s.lockCursor && s.offsetX == -5);
		CHECK(s.menu[static_cast<int>(MenuKind::kMap)].fps == -1.0f && !s.menu[static_cast<int>(MenuKind::kMap)].disableVSync);
		CHECK(s.menu[static_cast<int>(MenuKind::kBarter)].fps == 30.0f);
		CHECK(KindOf("Loading Menu") == MenuKind::kLoading && KindOf("loading menu") == MenuKind::kLoading && KindOf("HUD Menu") == MenuKind::kOther && KindOf("") == MenuKind::kOther);
	}

	Settings Read(const std::string& a_text, std::size_t* a_warnings = nullptr)
	{
		IniPair ini;
		ini.main.Parse(a_text);
		const auto s = ReadSettings(ini, {});
		if (a_warnings) *a_warnings = ini.warnings.size();
		return s;
	}

	// 間違った値は、危険な設定にならず、記録が残る。正しい値の意味は 0.5.12 と同じ。
	void BadSettingsTest()
	{
		std::size_t warnings = 0;
		for (const char* bad : { "", "abc", "nan", "inf", "-nan", "16.7ms", "0.0166", "--60", "60,5", "0x" }) {
			const auto s = Read(std::string("[Render]\nFramerateLimit=") + bad + "\n", &warnings);
			CHECK(s.gameLimit <= 0.0f && !s.HasLimits() && LimitToUs(s.gameLimit) == 0);
			CHECK(warnings == 1);
			const auto h = Read(std::string("[HAVOK]\nEnabled=true\nMinimumFramerate=") + bad + "\nMaximumFramerate=" + bad + "\n", &warnings).havok;
			CHECK(h.minFps == 60.0f && h.maxFps == 0.0f && warnings == 2);
			CHECK(Read(std::string("[Papyrus]\nUpdateBudgetBase=") + bad, &warnings).papyrus.budgetBase >= 0.1f);
			CHECK(std::isfinite(Read(std::string("[Controls]\nDialogueLookEdgeFix=") + bad).controls.mapSpeed));
		}
		for (const char* good : { "60", "60.0", " 60 ", "60fps", "60 Hz", "+60", "6e1" }) CHECK(Read(std::string("[Render]\nFramerateLimit=") + good, &warnings).gameLimit == 60.0f && warnings == 0);
		CHECK(Read("[Render]\nFramerateLimit=0\n", &warnings).gameLimit == 0.0f && warnings == 0);
		CHECK(Read("[Render]\nFramerateLimit=-1\n", &warnings).gameLimit == -1.0f && warnings == 0);
		for (const char* huge : { "5000", "1e99", "999999999999999999999999999" }) CHECK(Read(std::string("[Render]\nFramerateLimit=") + huge, &warnings).gameLimit == 1000.0f && warnings == 1);
		for (const char* bad : { "1x1", "0x0", "-1x720", "99999x99999", "1280", "1280x", "ax720" }) {
			const auto s = Read(std::string("[Render]\nResolution=") + bad + "\n", &warnings);
			CHECK(s.width == -1 && s.height == -1 && warnings >= 1);
		}
		for (const char* bad : { "abc", "", "-3", "99999" }) {
			const auto s = Read(std::string("[Render]\nMaxFrameLatency=") + bad + "\nSwapBufferCount=" + bad + "\nMaximumRefreshRate=" + bad + "\nVSyncPresentInterval=" + bad + "\n", &warnings);
			CHECK(s.maxFrameLatency >= 0 && s.maxFrameLatency <= 16 && s.bufferCount >= -1 && s.bufferCount <= 8 && s.vsyncInterval >= 1 && s.vsyncInterval <= 4);
		}
		CHECK(Read("[Render]\nSwapEffect=abc\n", &warnings).swapEffect == -2 && warnings == 1);
		const auto h = Read("[HAVOK]\nEnabled=true\nMinimumFramerate=10\nMaximumFramerate=10\nMaxTimeComplexOffset=500\nPhysicsDamageMult=9\n").havok;
		CHECK(h.enabled && h.minFps == 30.0f && h.maxFps == 30.0f && h.complexOffset == 30.0f && h.damageMult == 1.0f);
		CHECK(Read("[Main]\nAdjustGameSettings=false\n", &warnings).adjustGameSettings && warnings == 1);
		CHECK(!Read("[General]\nAdjustGameSettings=false\n", &warnings).adjustGameSettings && warnings == 0);
		// _custom の間違った値は、本体の値を隠さない。
		IniPair ini;
		ini.main.Parse("[Render]\nFramerateLimit=60\n");
		ini.custom.Parse("[Render]\nFramerateLimit=abc\n");
		CHECK(ReadSettings(ini, {}).gameLimit == 60.0f && ini.warnings.size() == 1);
		// D2 の既定値(0.5.12 のコード)。
		const auto d = Read("");
		CHECK(!d.havok.enabled && d.havok.dynamic && d.controls.map && !d.controls.dialogueEdge && d.misc.skipMissingIni && !d.papyrus.dynamicBudget && d.papyrus.budgetMaxFps == 144.0f);
	}

	void ScreenTest()
	{
		DXGI_SWAP_CHAIN_DESC game{};
		game.BufferDesc = { 1280, 720, { 60, 1 }, DXGI_FORMAT_R8G8B8A8_UNORM };
		game.BufferCount = 1;
		game.Windowed = TRUE;
		game.Flags = 2;
		auto wanted = game;
		wanted.BufferCount = 3;
		wanted.Flags = 0x802;
		HRESULT first, hr;
		int     calls = 0;
		const auto create = [&](int a_failures) {
			return [&calls, a_failures](const DXGI_SWAP_CHAIN_DESC&) mutable { ++calls; return a_failures-- > 0 ? E_FAIL : S_OK; };
		};
		Screen screen;
		auto   desc = game;
		CHECK(CreateScreen(desc, wanted, true, screen, first, hr, create(2)) == Created::kFailed && calls == 2 && FAILED(hr));
		CHECK(!screen.valid && !screen.tearing && std::memcmp(&desc, &game, sizeof(desc)) == 0);  // 失敗を、有効として残さない
		calls = 0;
		CHECK(CreateScreen(desc, wanted, true, screen, first, hr, create(1)) == Created::kFallback && calls == 2 && SUCCEEDED(hr) && FAILED(first));
		CHECK(screen.valid && !screen.tearing && screen.flags == 2 && screen.width == 1280 && desc.BufferCount == 1);
		calls = 0;
		CHECK(CreateScreen(desc, wanted, false, screen, first, hr, create(0)) == Created::kAsWanted && calls == 1);
		CHECK(screen.valid && screen.tearing && screen.flags == 0x802 && screen.width == 0 && desc.BufferCount == 3);
		calls = 0;
		desc = game;
		CHECK(CreateScreen(desc, wanted, false, screen, first, hr, create(2)) == Created::kFailed && screen.tearing && screen.flags == 0x802);  // 前の画面の値は残る
		calls = 0;
		desc = game;
		CHECK(CreateScreen(desc, game, false, screen, first, hr, create(1)) == Created::kFailed && calls == 1);  // 同じ値では、やり直さない
	}

	int     g_handled = 0, g_originalSeen = 0, g_otherSeen = 0;
	WNDPROC g_other = nullptr;
	LRESULT CALLBACK GameProc(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_APP) { ++g_originalSeen; return 42; } return DefWindowProcA(w, m, a, b); }
	LRESULT CALLBACK OtherProc(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_APP) ++g_otherSeen; return CallWindowProcA(g_other, w, m, a, b); }
	void Handler(HWND, UINT m, WPARAM, LPARAM) { if (m == WM_APP) ++g_handled; }

	// 本物のウィンドウ(表示しない)で、割り込み、重ね掛け、破棄、作り直しを確かめる。
	void WindowTest()
	{
		WNDCLASSA c{};
		c.lpfnWndProc = &GameProc;
		c.hInstance = GetModuleHandleA(nullptr);
		c.lpszClassName = "skyshim_displaytweaks_test";
		CHECK(RegisterClassA(&c));
		const auto make = [&] { return CreateWindowExA(0, c.lpszClassName, "", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, c.hInstance, nullptr); };
		const auto proc = [](HWND w) { return reinterpret_cast<WNDPROC>(GetWindowLongPtrA(w, GWLP_WNDPROC)); };
		const auto set = [](HWND w, WNDPROC p) { return reinterpret_cast<WNDPROC>(SetWindowLongPtrA(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(p))); };
		const char* error = nullptr;
		CHECK(!AttachWindow(nullptr, &Handler, error) && error);
		HWND a = make();
		CHECK(AttachWindow(a, &Handler, error) && SendMessageA(a, WM_APP, 0, 0) == 42 && g_handled == 1 && g_originalSeen == 1);
		CHECK(AttachWindow(a, &Handler, error) && SendMessageA(a, WM_APP, 0, 0) == 42 && g_handled == 2);  // 2 回目は重ねない
		const WNDPROC ours = proc(a);
		// 作り直し: 2 つのウィンドウが、それぞれの元の処理を使う。
		HWND b = make();
		CHECK(AttachWindow(b, &Handler, error));
		DestroyWindow(a);
		CHECK(!IsAttached(a) && IsAttached(b) && SendMessageA(b, WM_APP, 0, 0) == 42 && g_handled == 3);
		// ほかの MOD が上に重ねる。もう 1 回付けようとしても、お互いを呼び続ける輪を作らない。
		g_other = set(b, &OtherProc);
		CHECK(g_other == ours && SendMessageA(b, WM_APP, 0, 0) == 42 && g_otherSeen == 1 && g_handled == 4);
		CHECK(!AttachWindow(b, &Handler, error) && error && SendMessageA(b, WM_APP, 0, 0) == 42 && g_handled == 5);
		DestroyWindow(b);
		CHECK(!IsAttached(b));
		// 破棄の後に、ほかの MOD がこちらを呼んでも、古い情報を使わない。
		CHECK(CallWindowProcA(ours, b, WM_APP, 0, 0) == 0 && g_handled == 5);
		// 何回作り直しても、表が埋まらない。
		for (int i = 0; i < 40; ++i) {
			HWND w = make();
			CHECK(AttachWindow(w, &Handler, error) && SendMessageA(w, WM_APP, 0, 0) == 42);
			DestroyWindow(w);
			CHECK(!IsAttached(w));
		}
		// 先にほかの MOD が付けていた場合は、その処理を通る。
		HWND d = make();
		g_other = set(d, &OtherProc);
		CHECK(AttachWindow(d, &Handler, error) && SendMessageA(d, WM_APP, 0, 0) == 42 && g_otherSeen == 3);
		DestroyWindow(d);
		UnregisterClassA(c.lpszClassName, c.hInstance);
	}

	void MenuTest()
	{
		IniPair ini;
		ini.main.Parse("[Render]\nUIFramerateLimit=60\nUIFramerateLimitMap=-1\nLoadingScreenFramerateLimit=30\nLoadingScreenFramerateLimitVSyncOff=false\n");
		MenuLimits m;
		m.Configure(ReadSettings(ini, {}));
		CHECK(!m.Get().active);
		m.OnMenu(MenuKind::kInventory, true, true);   // 個別の設定なし → 全体の 60
		CHECK(m.Get().active && m.Get().us == 16666 && m.Get().disableVSync);
		m.OnMenu(MenuKind::kMap, true, true);         // 制限しないと明示
		CHECK(m.Get().active && m.Get().us == 0);
		m.OnMenu(MenuKind::kLoading, true, true);
		CHECK(m.Get().us == 33333 && !m.Get().disableVSync);
		m.OnMenu(MenuKind::kLoading, false, true);    // まだ地図が開いている
		CHECK(m.Get().active && m.Get().us == 0);
		m.OnMenu(MenuKind::kMap, false, false);       // 全部閉じた
		CHECK(!m.Get().active);
	}

	struct Load { double mean, worst, sd, cpu; };

	// a_ms の周期を a_count 回。途中で a_work ミリ秒の仕事をする。cpu は、待ちの間に使った CPU の割合。
	template <class F>
	Load Run(double a_ms, int a_count, double a_work, F&& a_wait)
	{
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		const double        toMs = 1000.0 / static_cast<double>(f.QuadPart);
		std::vector<double> t;
		a_wait();
		std::uint64_t c0, c1, spent = 0;
		QueryThreadCycleTime(GetCurrentThread(), &c0);
		const auto tsc0 = __rdtsc();
		auto       last = Now();
		for (int i = 0; i < a_count; ++i) {
			const auto until = Now() + static_cast<std::int64_t>(a_work / toMs);
			while (Now() < until) YieldProcessor();
			std::uint64_t w0, w1;
			QueryThreadCycleTime(GetCurrentThread(), &w0);
			a_wait();
			QueryThreadCycleTime(GetCurrentThread(), &w1);
			spent += w1 - w0;
			const auto now = Now();
			t.push_back(static_cast<double>(now - last) * toMs);
			last = now;
		}
		QueryThreadCycleTime(GetCurrentThread(), &c1);
		const auto total = __rdtsc() - tsc0;
		double     sum = 0, sq = 0, worst = 0;
		for (const double v : t) { sum += v; worst = (std::max)(worst, std::abs(v - a_ms)); }
		for (const double v : t) sq += (v - sum / a_count) * (v - sum / a_count);
		return { sum / a_count, worst, std::sqrt(sq / a_count), 100.0 * static_cast<double>(spent) / static_cast<double>(total) };
	}

	void LimiterTest()
	{
		for (const double fps : { 60.0, 144.0, 240.0 }) {
			const auto   us = LimitToUs(static_cast<float>(fps));
			const double ms = static_cast<double>(us) / 1000.0;
			const int    n = static_cast<int>(fps * 2);
			FrameLimiter limiter;
			const bool   timer = limiter.Init();
			const auto   ours = Run(ms, n, ms * 0.4, [&] { limiter.Wait(us); });
			// 元の 0.5.12 の待ち方(前に待ち終えた時刻から数え、Sleep(0) を回す)。
			LARGE_INTEGER f;
			QueryPerformanceFrequency(&f);
			auto       last = Now();
			const auto old = Run(ms, n, ms * 0.4, [&] { const auto end = last + us * f.QuadPart / 1000000; while (Now() < end) Sleep(0); last = Now(); });
			printf("  %3.0f FPS (%.3f ms)  built-in: mean %.4f sd %.4f worst %.3f cpu %.1f%%   0.5.12: mean %.4f sd %.4f worst %.3f cpu %.1f%%\n", fps, ms, ours.mean, ours.sd, ours.worst, ours.cpu, old.mean, old.sd, old.worst, old.cpu);
			CHECK(std::abs(ours.mean - ms) < ms * 0.01);
			if (timer) CHECK(ours.cpu < old.cpu * 0.6);
		}
		// 遅れた後に、短いフレームを続けて出して取り戻そうとしない。
		FrameLimiter limiter;
		limiter.Init();
		limiter.Wait(10000);
		Sleep(60);
		limiter.Wait(10000);
		const auto a = Now();
		limiter.Wait(10000);
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		const double ms = static_cast<double>(Now() - a) * 1000.0 / static_cast<double>(f.QuadPart);
		CHECK(ms > 9.5);
	}
}

int main(int argc, char** argv)
{
	if (argc > 1) {
		IniPair ini;
		if (!ini.main.Load(argv[1])) { printf("cannot read %s\n", argv[1]); return 1; }
		const auto s = ReadSettings(ini, {});
		printf("vsync=%u max_rr=%d limit=%g loading=%g/%d extra=%d,%d lock=%d ghost=%d swap=%d scaling=%d map_vsync_off=%d\n", s.vsync ? s.vsyncInterval : 0, s.maxRefreshRate, s.gameLimit, s.menu[1].fps, s.menu[1].disableVSync, s.loadingExtra,
			s.loadingExtraPostLoad, s.lockCursor, s.disableGhosting, s.swapEffect, s.scalingMode, s.menu[static_cast<int>(MenuKind::kMap)].disableVSync);
	}
	SettingsTest();
	BadSettingsTest();
	ScreenTest();
	WindowTest();
	MenuTest();
	LimiterTest();
	printf(g_failed ? "FAILED %d\n" : "PASS\n", g_failed);
	return g_failed ? 1 : 0;
}
