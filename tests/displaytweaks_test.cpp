// src/displaytweaks の、ゲームに依存しない部分の確認(設定、メニューの制限、待ち、画面の作成、ウィンドウの割り込み、物理の時間、中継コード)。戻り値 0 が合格。
// 引数に ini のパスを渡すと、読んだ主な値を表示する。
#include "displaytweaks/frame_limiter.h"
#include "displaytweaks/havok.h"
#include "displaytweaks/menu_limits.h"
#include "displaytweaks/settings.h"
#include "displaytweaks/stubs.h"
#include "displaytweaks/swap_chain.h"
#include "displaytweaks/window_hook.h"

#include <xbyak/xbyak.h>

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

	bool Near(float a, float b, float a_error = 1e-5f) { return std::abs(a - b) <= a_error * (std::max)(1.0f, std::abs(b)); }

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
		// OSD
		CHECK(!Read("").osd.enabled && Read("").osd.show == (OsdSettings::kFps | OsdSettings::kFrametime));
		const auto o = Read("[OSD]\nEnable=true\nShow=fps, VRAM\nUpdateInterval=0.3\nComboKey=3\nToggleKey=0x3B\nAlign=4\nOffset=8 9\nScale=1.0 0.9\nColor=255 0 0 128\nOutlineColor=0 0 255\n", &warnings).osd;
		CHECK(warnings == 0 && o.enabled && o.show == (OsdSettings::kFps | OsdSettings::kVram) && o.comboKey == 0x1D && o.toggleKey == 0x3B && o.align == 4 && o.offsetX == 8 && o.offsetY == 9);
		CHECK(o.scaleY == 0.9f && o.color[0] == 1.0f && o.color[1] == 0.0f && Near(o.color[3], 128.0f / 255.0f) && o.outlineColor[2] == 1.0f && o.outlineColor[3] == 1.0f);
		const auto bad = Read("[OSD]\nEnable=true\nShow=fps,abc\nUpdateInterval=nan\nToggleKey=9999\nAlign=7\nOffset=a b\nScale=0\nColor=red\n", &warnings).osd;
		CHECK(warnings == 6 && bad.show == OsdSettings::kFps && bad.interval == 1.0f && bad.toggleKey == 0xD2 && bad.align == 1 && bad.offsetX == 4 && bad.scaleX == 1.0f && bad.color[1] == 1.0f);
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

	void HavokTest()
	{
		havok::Range r;
		r.shortest = 1.0f / 240.0f;
		r.longest = 1.0f / 60.0f;
		CHECK(Near(havok::Calculate(1.0f / 120.0f, r).maxTime, 1.0f / 120.0f) && Near(havok::Calculate(1.0f / 120.0f, r).maxTimeComplex, 1.0f / 90.0f));
		CHECK(Near(havok::Calculate(1.0f / 60.0f, r).maxTimeComplex, 1.0f / 30.0f));   // ゲームの既定(1/60、1/30)と同じ
		CHECK(havok::Calculate(1.0f, r).maxTime == r.longest && havok::Calculate(1e-6f, r).maxTime == r.shortest);
		for (const float bad : { 0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN() }) CHECK(havok::Calculate(bad, r).maxTime == r.shortest);
		r.performance = true;
		CHECK(Near(havok::Calculate(1.0f / 120.0f, r).maxTime, 1.0f / 90.0f));
		CHECK(havok::KnownMaxFps(0, 0) == 0.0f && havok::KnownMaxFps(144, 60) == 60.0f && havok::KnownMaxFps(60, 144) == 60.0f && havok::KnownMaxFps(0, 90) == 90.0f && havok::KnownMaxFps(60, -1) == 60.0f);
		havok::Budget b;
		b.Configure(1.2f, 120.0f);
		CHECK(Near(b.Next(1.0f / 60.0f), 1.2f) && Near(b.Next(1.0f / 120.0f), 0.6f));  // 短くなるときは、すぐ
		const float slow = b.Next(1.0f / 60.0f);
		CHECK(slow > 0.6f && slow < 0.62f);                                             // 長くなるときは、少しずつ
		for (int i = 0; i < 2000; ++i) b.Next(1.0f / 60.0f);
		CHECK(Near(b.Next(1.0f / 60.0f), 1.2f) && Near(b.Next(std::numeric_limits<float>::quiet_NaN()), 0.6f));
	}

	// 中継コードを、レジスターを決めて動かす。
	struct Registers
	{
		float         xmm[16][4]{};
		std::uint64_t rax{ 0 }, rcx{ 0 }, rbx{ 0 }, rbp{ 0 }, r14{ 0 }, zero{ 0 };  // zero = 1 なら ZF を立てて入る
		std::uint32_t stack30{ 0 }, exit{ 0 };                                        // [rsp+30h]、戻った場所(1 か 2)
	};
	struct Bench : Xbyak::CodeGenerator
	{
		std::uintptr_t back[2]{};  // 戻り先(1 と 2)
		Xbyak::Label   run;
		Bench() : CodeGenerator(4096)
		{
			using namespace Xbyak::util;
			// void run(Registers* rcx, void* rdx)
			L(run);
			for (const auto& r : { rbx, rbp, rsi, rdi, r12, r13, r14, r15 }) push(r);
			sub(rsp, 0xA8);
			for (int i = 6; i < 16; ++i) movups(ptr[rsp + (i - 6) * 16], Xbyak::Xmm(i));
			mov(rsi, rcx);
			mov(r11, rdx);
			for (int i = 0; i < 16; ++i) movups(Xbyak::Xmm(i), ptr[rsi + i * 16]);
			sub(rsp, 0x48);  // 揃えは、関数の途中と同じ(16 の倍数)
			mov(rbx, ptr[rsi + offsetof(Registers, rbx)]);
			mov(rbp, ptr[rsi + offsetof(Registers, rbp)]);
			mov(r14, ptr[rsi + offsetof(Registers, r14)]);
			mov(rcx, ptr[rsi + offsetof(Registers, rcx)]);
			cmp(qword[rsi + offsetof(Registers, zero)], 1);
			mov(rax, ptr[rsi + offsetof(Registers, rax)]);
			jmp(r11);
			Xbyak::Label one, two, save;
			L(one); mov(r10d, 1); jmp(save);
			L(two); mov(r10d, 2); jmp(save);
			L(save);
			mov(ptr[rsi + offsetof(Registers, exit)], r10d);
			mov(ptr[rsi + offsetof(Registers, rax)], rax);
			mov(ptr[rsi + offsetof(Registers, rcx)], rcx);
			mov(r10d, ptr[rsp + 0x30]);
			mov(ptr[rsi + offsetof(Registers, stack30)], r10d);
			for (int i = 0; i < 16; ++i) movups(ptr[rsi + i * 16], Xbyak::Xmm(i));
			add(rsp, 0x48);
			for (int i = 6; i < 16; ++i) movups(Xbyak::Xmm(i), ptr[rsp + (i - 6) * 16]);
			add(rsp, 0xA8);
			for (const auto& r : { r15, r14, r13, r12, rdi, rsi, rbp, rbx }) pop(r);
			ret();
			ready();
			back[0] = reinterpret_cast<std::uintptr_t>(one.getAddress());
			back[1] = reinterpret_cast<std::uintptr_t>(two.getAddress());
		}
		void Run(const stubs::Code& a_code, Registers& a_regs)
		{
			auto* const page = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
			std::memcpy(page, a_code.bytes, a_code.size);
			reinterpret_cast<void (*)(Registers*, void*)>(const_cast<std::uint8_t*>(run.getAddress()))(&a_regs, page);
			VirtualFree(page, 0, MEM_RELEASE);
		}
	};

	std::uint64_t g_args[2];
	void  Take2(std::uint64_t a, std::uint64_t b) { g_args[0] = a; g_args[1] = b; }
	bool  TakeTrue(std::uint64_t a) { g_args[0] = a; return true; }
	bool  TakeFalse(std::uint64_t a) { g_args[0] = a; return false; }
	void  TakeForm(std::uint64_t a) { g_args[1] = a; }
	float Give() { return 0.75f; }

	void StubTest()
	{
		Bench       b;
		const float time = 0.01f;
		float       setting = 0.5f;
		const float* const pointer = &setting;
		const auto  one = b.back[0], two = b.back[1];
		{
			// 最後が ret なので、戻り先を積んだ小さな関数から呼ぶ形で確かめる。
			const auto code = stubs::PhysicsDamage(&time, 0.5f);
			CHECK(code.bytes[0] == 0xF3 && code.size <= sizeof(code.bytes));
			auto* const page = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
			std::memcpy(page, code.bytes, code.size);
			CHECK(Near(reinterpret_cast<float (*)(float, float, float)>(page)(3.0f, 99.0f, 2.0f), 3.0f * 2.0f * 60.0f * time * 0.5f));
			VirtualFree(page, 0, MEM_RELEASE);
		}
		{ Registers r; r.xmm[0][0] = 5; b.Run(stubs::MovementThreshold(one, 0.25f), r); CHECK(r.exit == 1 && r.xmm[9][0] == 0.25f && r.stack30 == 0x7F7FFFFF && r.xmm[0][0] == 5); }
		{ Registers r; r.rax = 11; r.rbx = 22; b.Run(stubs::SittingLook(one, reinterpret_cast<const void*>(&Take2)), r); CHECK(r.exit == 1 && g_args[0] == 11 && g_args[1] == 22); }
		{
			Registers r; b.Run(stubs::MapMove(one, &pointer, &time, 2.0f, true), r);
			CHECK(r.exit == 1 && Near(r.xmm[2][0], 0.5f * 60 * 2 * time) && r.xmm[1][0] == 0);
			setting = 0.25f;  // ゲームの中で設定が替わったら、従う
			Registers q; b.Run(stubs::MapMove(one, &pointer, &time, 2.0f, false), q);
			CHECK(q.exit == 1 && Near(q.xmm[1][0], 0.25f * 60 * 2 * time) && q.xmm[2][0] == 0);
			setting = 0.5f;
		}
		{ Registers r; r.xmm[0][0] = 7; b.Run(stubs::VanityCamera(one, &pointer, &time), r); CHECK(r.exit == 1 && Near(r.xmm[0][0], 7 - 0.5f * 60 * time)); }
		{ Registers r; r.xmm[0][0] = 7; b.Run(stubs::DialogueLook(one, &pointer, &time), r); CHECK(r.exit == 1 && Near(r.xmm[1][0], 0.5f * 60 * time) && r.xmm[0][0] == 7); }
		{ float object[16]{}; Registers r; r.xmm[0][0] = 7; r.rbx = reinterpret_cast<std::uint64_t>(object); b.Run(stubs::DialogueEdge(one, reinterpret_cast<const void*>(&Take2)), r); CHECK(r.exit == 1 && object[11] == 7 && g_args[0] == r.rbx); }
		{ float object[8]{}; object[7] = 3; Registers r; r.xmm[4][0] = 2; r.rcx = reinterpret_cast<std::uint64_t>(object); b.Run(stubs::GamepadCursor(one, &time), r); CHECK(r.exit == 1 && Near(r.xmm[4][0], 6 * 60 * time) && r.rcx == reinterpret_cast<std::uint64_t>(object)); }
		{ Registers r; r.xmm[1][0] = 3; b.Run(stubs::Lockpick(one), r); CHECK(r.exit == 1 && Near(r.xmm[1][0], 3 * 0.016667f)); }
		{ Registers r; r.xmm[0][0] = 2; r.xmm[1][0] = 3; r.xmm[2][0] = 35; b.Run(stubs::FreeCameraVertical(one), r); CHECK(r.exit == 1 && r.xmm[0][0] == 6 && Near(r.xmm[2][0], 2)); }
		{ float object[16]{}; object[9] = 8; Registers r; r.rax = reinterpret_cast<std::uint64_t>(object); r.xmm[8][0] = 2; r.xmm[1][0] = 3; b.Run(stubs::FreeCameraForward(one), r); CHECK(r.exit == 1 && r.xmm[10][0] == 8 && r.xmm[8][0] == 120); }
		for (const bool walking : { true, false }) { Registers r; r.zero = walking; r.xmm[0][0] = 3; b.Run(stubs::FreeCameraUp(one, &pointer, &time), r); CHECK(r.exit == 1 && Near(r.xmm[3][0], 3 * (walking ? 1.0f : 0.5f) * 20 * time)); }
		{ Registers r; r.r14 = 33; b.Run(stubs::LoadIni(one, reinterpret_cast<const void*>(&TakeForm)), r); CHECK(r.exit == 1 && g_args[1] == 33); }
		{
			Registers r; r.r14 = 44; r.rbp = 55; g_args[1] = 0;
			b.Run(stubs::LoadScreen(one, two, reinterpret_cast<const void*>(&TakeTrue), reinterpret_cast<std::uintptr_t>(&TakeForm)), r);
			CHECK(r.exit == 1 && g_args[0] == 44 && g_args[1] == 55);
			g_args[1] = 0;
			b.Run(stubs::LoadScreen(one, two, reinterpret_cast<const void*>(&TakeFalse), reinterpret_cast<std::uintptr_t>(&TakeForm)), r);
			CHECK(r.exit == 2 && g_args[1] == 0);
		}
		{ Registers r; b.Run(stubs::UpdateBudget(one, reinterpret_cast<const void*>(&Give)), r); CHECK(r.exit == 1 && r.xmm[6][0] == 0.75f); }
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

	struct Load { double mean, worst, sd, cpu, median; };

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
		std::nth_element(t.begin(), t.begin() + t.size() / 2, t.end());
		for (const double v : t) sq += (v - sum / a_count) * (v - sum / a_count);
		return { sum / a_count, worst, std::sqrt(sq / a_count), 100.0 * static_cast<double>(spent) / static_cast<double>(total), t[t.size() / 2] };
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
			CHECK(std::abs(ours.median - ms) < ms * 0.01);  // 平均は、ほかの処理の負荷で動く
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
	HavokTest();
	StubTest();
	MenuTest();
	LimiterTest();
	printf(g_failed ? "FAILED %d\n" : "PASS\n", g_failed);
	return g_failed ? 1 : 0;
}
