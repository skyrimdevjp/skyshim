// src/displaytweaks の、ゲームに依存しない部分の確認(設定、メニューの制限、待ち)。戻り値 0 が合格。
// 引数に ini のパスを渡すと、読んだ主な値を表示する。
#include "displaytweaks/frame_limiter.h"
#include "displaytweaks/menu_limits.h"
#include "displaytweaks/settings.h"

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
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
	MenuTest();
	LimiterTest();
	printf(g_failed ? "FAILED %d\n" : "PASS\n", g_failed);
	return g_failed ? 1 : 0;
}
