// SSE Display Tweaks 0.5.12(SlavicPotato、MIT。同じフォルダの LICENSE)の render.cpp、window.cpp、events.cpp を、Skyshim の部品で書き直したもの。
// 移植元: https://github.com/SlavicPotato/SSEDisplayTweaks のコミット 41668a7(D1 の範囲の原本は third_party\SSEDisplayTweaks-MIT)。
// 主な変更:
//   - 割り込みは hooks::PatchSet で入れる(書く前に全部の命令を検査し、失敗したら全部戻す)。Xbyak の中継コードは使わず、普通の関数を呼ぶ。
//   - CreateDXGIFactory の割り込みを無くした。画面の能力は、作成に使うアダプターの親から調べる。
//   - 文字列の表の準備(35548 +0xA32)の割り込みを無くした。メニューは名前で見分ける。
//   - 作成に失敗したら元の設定でもう 1 回試す。装置が失われたとき、ほかの DLL が割り込みを替えたときは、元の動作に戻る(休止)。
//   - tearing の付いた表示が断られたら(排他の全画面への切り替えなど)、その表示だけ tearing 無しでやり直す。
//   - 元の WNDPROC は、ウィンドウごとに持つ(window_hook.cpp)。画面の作成の状態は、成功したときだけ替える(swap_chain.h)。
// Havok、操作、そのほか、Papyrus は tweaks.cpp、OSD は osd.cpp。
#include "displaytweaks.h"

#include "frame_limiter.h"
#include "hooks/patchset.h"
#include "menu_limits.h"
#include "settings.h"
#include "user_dir.h"

#include "RE/Skyrim.h"
#include "REL/Relocation.h"

#include <Windows.h>

#include <ShlObj.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

// Windows.h を使うもの(CommonLib の後に置く)。
#include "osd.h"
#include "swap_chain.h"
#include "tweaks.h"
#include "window_hook.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace skyshim::displaytweaks
{
#if defined(SKYRIM_SUPPORT_AE)
	Result Install(LogFn a_log)
	{
		a_log("DISPLAY_TWEAKS=off (1.5.97 only)");
		return Result::kOff;
	}
	void OnMessage(std::uint32_t) {}
#else
	namespace
	{
		using Microsoft::WRL::ComPtr;

		LogFn           g_log = nullptr;
		Settings        g_settings;
		hooks::PatchSet g_patches{ "displaytweaks" };
		std::uintptr_t  g_loadPluginIni = 0, g_createDevice = 0;
		std::uintptr_t  g_renderer = 0;                // ゲームの描画の構造体へのポインターがある場所(524728)
		using CreateWindowExA_t = decltype(&::CreateWindowExA);
		using GetClientRect_t = decltype(&::GetClientRect);
		CreateWindowExA_t* g_createWindow = nullptr;   // ゲームの取り込み表の中の場所。呼ぶたびに読む(ほかの DLL が替えていれば、そちらを通る)
		GetClientRect_t*   g_getClientRect = nullptr;

		// 休止: 割り込みは残したまま、ゲームの元の処理と同じ動作をする。有効に戻ることは無い。
		//   元に戻る: 表示の間隔と flags、フレーム制限、画面モードの変更(ResizeTarget)、カーソルの固定、最小化、bLockFramerate、iFPSClamp、固定した物理の時間。
		//   次の起動まで残る: 作った画面の形式と flags、引き伸ばしたウィンドウと、それに合わせた ResizeBuffers と GetClientRect の値、
		//   ウィンドウの位置、起動のときに決まる定数。どれも、作った画面と一致していないと失敗や表示のずれになるので、変えない。
		std::atomic<bool> g_passive{ false };

		// 表示(表示のスレッドだけが使う。作成のときの初期化を除く)
		FrameLimiter      g_limiter;
		MenuLimits        g_menuLimits;
		bool              g_limiterOn = false;
		std::int64_t      g_gameLimitUs = 0;
		std::int64_t      g_frequency = 10000000;
		int               g_skipTearing = 0;           // この回数の表示の間、tearing を付けない
		std::atomic<std::int64_t> g_extraUntil{ 0 };   // ロード画面の制限を、閉じた後も続ける期限(QPC)
		std::atomic<int>  g_loadState{ 0 };            // 1 = ロードか新規開始の直後
		SRWLOCK           g_menuLock = SRWLOCK_INIT;

		Screen            g_screen;                    // 実際に作れた画面

		// ウィンドウ
		std::atomic<HWND> g_upscaleWindow{ nullptr };  // 引き伸ばして表示しているウィンドウ。g_upscaleRect を書いた後に入れる
		bool              g_upscaled = false;          // 最後に作ったウィンドウを引き伸ばした(画面を作るまでの受け渡し)
		RECT              g_upscaleRect{};
		std::atomic<bool> g_cursorLocked{ false };     // こちらがカーソルを固定した

		// 替えたゲームの設定の、元の値(休止のときに戻す)
		RE::Setting* g_lockFramerate = nullptr;
		RE::Setting* g_fpsClamp = nullptr;
		bool         g_oldLockFramerate = false;
		std::int32_t g_oldFpsClamp = 0;

		// 試験用の失敗(環境変数 SKYSHIM_DISPLAY_TWEAKS_TEST)。write = 途中の書き込み、corrupt = 書き込みと、元に戻す書き込み、
		// device = 1 回目の装置の作成、device2 = 2 回とも、passive = メインメニューで休止、lost = メインメニューの後の表示で装置が失われたことにする。
		// rate = 1 秒ごとに、表示の回数、制限、Present と待ちにかかった時間を記録する(CountFrame)。
		bool TestMode(const char* a_what)
		{
			const char* const v = std::getenv("SKYSHIM_DISPLAY_TWEAKS_TEST");
			return v && std::strcmp(v, a_what) == 0;
		}

		std::int64_t Ticks()
		{
			LARGE_INTEGER t;
			QueryPerformanceCounter(&t);
			return t.QuadPart;
		}

		void UnlockCursor()
		{
			if (g_cursorLocked.exchange(false)) ClipCursor(nullptr);
		}

		void GoPassive(const char* a_reason)
		{
			if (g_passive.exchange(true)) return;
			UnlockCursor();
			tweaks::OnPassive();
			if (g_lockFramerate) g_lockFramerate->data.b = g_oldLockFramerate;
			if (g_fpsClamp) g_fpsClamp->data.i = g_oldFpsClamp;
			g_log("DISPLAY_TWEAKS=passive (%s); the game's own presentation is used", a_reason);
		}

		// ---- OSD ----

		Osd* g_osd = nullptr;  // 有効なときだけ作る。装置より後に壊すと危険なので、終了のときに解放しない

		// 組み込みのフォント(src/skyshim.rc)。
		constexpr int kFontResource = 1201;

		void CreateOsd(const DXGI_SWAP_CHAIN_DESC& a_desc, ID3D11Device* a_device, ID3D11DeviceContext* a_context)
		{
			if (!g_settings.osd.enabled || g_passive.load()) return;
			HMODULE self = nullptr;
			GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&CreateOsd), &self);
			const auto found = FindResourceW(self, MAKEINTRESOURCEW(kFontResource), MAKEINTRESOURCEW(10));  // RT_RCDATA
			const auto font = found ? LoadResource(self, found) : nullptr;
			if (!font) { g_log("DISPLAY_TWEAKS OSD=off (no built-in font)"); return; }
			RECT       client{};
			const bool known = GetClientRect(a_desc.OutputWindow, &client) && client.right > 0 && client.bottom > 0;
			// 装置が作り直されたら、前の装置の部品を捨てて、同じ Osd に作り直す(失敗したら、何も描かない)。ゲームは普段、1 回しか作らない。
			const bool again = g_osd != nullptr;
			auto       fresh = again ? nullptr : std::make_unique<Osd>();
			Osd* const osd = again ? g_osd : fresh.get();
			if (!osd->Create(a_device, a_context, g_settings.osd, LockResource(font), SizeofResource(self, found), known ? static_cast<float>(a_desc.BufferDesc.Width) / static_cast<float>(client.right) : 1.0f,
					known ? static_cast<float>(a_desc.BufferDesc.Height) / static_cast<float>(client.bottom) : 1.0f, g_log)) return;
			for (int i = 0; i < 3; ++i) if (const auto line = tweaks::OsdLine(i)) osd->AddLine(line);
			if (!again) g_osd = fresh.release();
			g_log("DISPLAY_TWEAKS OSD=PASS (toggle key 0x%X with 0x%X)", g_settings.osd.toggleKey, g_settings.osd.comboKey);
		}

		// ゲームの画面に描く。描く先はゲームの持ち物を毎回読むので、画面を作り直しても古いものを使わない。
		void DrawOsd()
		{
			const auto* const r = RE::BSGraphics::Renderer::GetRendererData();
			if (r) g_osd->Draw(reinterpret_cast<ID3D11RenderTargetView*>(r->renderWindows[0].renderView));
		}

		class KeySink final : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				// 押し続けているキーも毎回届くので、組のキーの状態を覚えておく必要は無い(離した知らせを受け損ねても、押したままにならない)。
				bool combo = false, toggle = false;
				for (const auto* e = a_event ? *a_event : nullptr; e; e = e->next) {
					const auto* const b = e->device == RE::INPUT_DEVICE::kKeyboard ? e->AsButtonEvent() : nullptr;
					if (!b) continue;
					if (b->idCode == g_settings.osd.comboKey && b->IsPressed()) combo = true;
					if (b->idCode == g_settings.osd.toggleKey && b->IsDown()) toggle = true;
				}
				if (combo && toggle && !g_passive.load(std::memory_order_relaxed)) g_log("DISPLAY_TWEAKS OSD %s", g_osd->Toggle() ? "shown" : "hidden");
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		KeySink g_keySink;

		// 試験用(rate)。表示のスレッドだけが使う。
		struct Rate { std::int64_t start{ 0 }, waited{ 0 }, presented{ 0 }, last{ 0 }, worst{ 0 }; int frames{ 0 }; };
		Rate g_rate;
		bool g_testRate = false;
		std::atomic<bool> g_testLost{ false };

		void CountFrame(std::int64_t a_limitUs, UINT a_interval, UINT a_flags)
		{
			const auto now = Ticks();
			++g_rate.frames;
			if (g_rate.last) g_rate.worst = (std::max)(g_rate.worst, now - g_rate.last);
			g_rate.last = now;
			if (g_rate.start && now - g_rate.start < g_frequency) return;
			if (g_rate.start) {
				const double ms = 1000.0 / static_cast<double>(g_frequency), n = g_rate.frames;
				g_log("DISPLAY_TWEAKS rate fps=%.1f limit_us=%lld interval=%u flags=0x%X wait_ms=%.3f present_ms=%.3f worst_ms=%.2f worst_wake_ms=%.2f", n * 1000.0 / ((now - g_rate.start) * ms), static_cast<long long>(a_limitUs), a_interval, a_flags,
					g_rate.waited * ms / n, g_rate.presented * ms / n, g_rate.worst * ms, static_cast<double>(g_limiter.TakeWorstWake()) / 1000.0);
				tweaks::LogState();
			}
			g_rate = {};
			g_rate.start = g_rate.last = now;
		}

		void WaitLimit(std::int64_t a_limitUs)
		{
			if (!g_testRate) { g_limiter.Wait(a_limitUs); return; }
			const auto begin = Ticks();
			g_limiter.Wait(a_limitUs);
			g_rate.waited += Ticks() - begin;
		}

		// 自分が書いた場所を読み返す。毎フレームは行わない。前の g_displaySites か所が表示。残り(tweaks.cpp)は、表示と独立に動くので、
		// ほかの DLL に替えられても、ログに書くだけでよい(替えた側が動く)。
		std::size_t g_displaySites = 0;
		void Check(const char* a_when)
		{
			if (g_patches.state() != hooks::State::kApplied || g_passive.load()) return;
			g_patches.StillOurs(g_log, g_displaySites);
			if (!g_patches.StillOurs(g_log, 0, g_displaySites)) GoPassive(a_when);
		}

		bool IsDeviceLost(HRESULT a_result)
		{
			return a_result == DXGI_ERROR_DEVICE_REMOVED || a_result == DXGI_ERROR_DEVICE_RESET || a_result == DXGI_ERROR_DEVICE_HUNG || a_result == DXGI_ERROR_DRIVER_INTERNAL_ERROR;
		}

		// ---- 表示 ----

		HRESULT PresentHook(IDXGISwapChain* a_swapChain)
		{
			if (g_passive.load(std::memory_order_relaxed)) {
				const auto* const renderer = *reinterpret_cast<const std::byte* const*>(g_renderer);
				return a_swapChain->Present(*reinterpret_cast<const std::uint32_t*>(renderer + 0x30), 0);
			}
			const auto&  s = g_settings;
			UINT         interval = s.vsync ? s.vsyncInterval : 0;
			std::int64_t limit = g_gameLimitUs;
			if (g_limiterOn) {
				if (const auto menu = g_menuLimits.Get(); menu.active) {
					limit = menu.us;
					if (menu.disableVSync) interval = 0;
				}
				if (const auto until = g_extraUntil.load(std::memory_order_relaxed)) {
					if (Ticks() < until) limit = LimitToUs(g_menuLimits.Limit(MenuKind::kLoading).fps);
					else g_extraUntil.store(0, std::memory_order_relaxed);
				}
				if (limit > 0 && s.limitMode == 0) WaitLimit(limit);
			}
			UINT flags = interval == 0 && g_screen.tearing ? DXGI_PRESENT_ALLOW_TEARING : 0;
			if (flags && g_skipTearing > 0) { --g_skipTearing; flags = 0; }
			if (g_osd) DrawOsd();
			const auto begin = g_testRate ? Ticks() : 0;
			HRESULT hr = a_swapChain->Present(interval, flags);
			if (g_testRate) g_rate.presented += Ticks() - begin;
			if (hr == DXGI_ERROR_INVALID_CALL && flags) {
				hr = a_swapChain->Present(interval, 0);
				if (SUCCEEDED(hr)) g_skipTearing = 120;
			}
			if (g_testLost.load(std::memory_order_relaxed)) hr = DXGI_ERROR_DEVICE_REMOVED;
			if (IsDeviceLost(hr)) {
				// 失敗はそのままゲームへ返す(作り直しはしない。ゲームにも、作り直す処理は無い)。
				char reason[64];
				sprintf_s(reason, "Present returned 0x%08lX", static_cast<unsigned long>(hr));
				GoPassive(reason);
				return hr;
			}
			if (g_limiterOn && limit > 0 && s.limitMode == 1) WaitLimit(limit);
			if (g_osd) g_osd->EndFrame(static_cast<double>(Ticks()) / static_cast<double>(g_frequency));
			if (g_testRate) CountFrame(limit, interval, flags);
			return hr;
		}

		// 75453 +0x217: 画面の大きさを直す。元の命令は ResizeBuffers(0, 0, 0, UNKNOWN, ALLOW_MODE_SWITCH)。
		HRESULT ResizeBuffersHook(IDXGISwapChain* a_swapChain)
		{
			// 休止の間も、作ったときの値を渡す(flags が違うと失敗し、大きさが違うと引き伸ばしが崩れる)。
			const Screen& s = g_screen;
			const UINT    flags = s.valid ? s.flags : DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
			const HRESULT hr = a_swapChain->ResizeBuffers(0, s.width, s.height, DXGI_FORMAT_UNKNOWN, flags);
			if (FAILED(hr)) g_log("DISPLAY_TWEAKS ResizeBuffers(%ux%u, flags 0x%X) returned 0x%08lX", s.width, s.height, flags, static_cast<unsigned long>(hr));
			return hr;
		}

		// 75454 +0x10F(全画面のときだけ): 作ったときの表示モードに合わせる。a_mode は、ゲームがウィンドウの大きさから作ったモード。
		HRESULT ResizeTargetHook(IDXGISwapChain* a_swapChain, const DXGI_MODE_DESC* a_mode)
		{
			return a_swapChain->ResizeTarget(g_screen.valid && !g_passive.load(std::memory_order_relaxed) ? &g_screen.mode : a_mode);
		}

		struct Capabilities { bool flipDiscard{ false }, flipSequential{ false }, tearing{ false }; };

		Capabilities QueryCapabilities(IDXGIAdapter* a_adapter)
		{
			Capabilities          c;
			ComPtr<IDXGIFactory>  factory;
			if (!a_adapter || FAILED(a_adapter->GetParent(IID_PPV_ARGS(&factory)))) {
				using Create_t = HRESULT(WINAPI*)(REFIID, void**);
				const auto dxgi = GetModuleHandleW(L"dxgi.dll");
				const auto create = dxgi ? reinterpret_cast<Create_t>(GetProcAddress(dxgi, "CreateDXGIFactory")) : nullptr;
				if (!create || FAILED(create(IID_PPV_ARGS(&factory)))) { g_log("DISPLAY_TWEAKS no DXGI factory; keeping the old presentation model"); return c; }
			}
			ComPtr<IDXGIFactory5> f5;
			ComPtr<IDXGIFactory4> f4;
			ComPtr<IDXGIFactory3> f3;
			if (SUCCEEDED(factory.As(&f5))) {
				BOOL allowed = FALSE;
				c = { true, true, SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowed, sizeof(allowed))) && allowed };
			} else if (SUCCEEDED(factory.As(&f4))) {
				c = { true, true, false };
			} else if (SUCCEEDED(factory.As(&f3))) {
				c = { false, true, false };
			}
			return c;
		}

		bool IsFlip(DXGI_SWAP_EFFECT a_effect) { return a_effect == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL || a_effect == DXGI_SWAP_EFFECT_FLIP_DISCARD; }

		const char* EffectName(DXGI_SWAP_EFFECT a_effect)
		{
			switch (a_effect) {
			case DXGI_SWAP_EFFECT_DISCARD: return "discard";
			case DXGI_SWAP_EFFECT_SEQUENTIAL: return "sequential";
			case DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL: return "flip_sequential";
			case DXGI_SWAP_EFFECT_FLIP_DISCARD: return "flip_discard";
			}
			return "unknown";
		}

		void ApplyTo(DXGI_SWAP_CHAIN_DESC& a_desc, IDXGIAdapter* a_adapter)
		{
			const auto&        s = g_settings;
			const bool         windowed = a_desc.Windowed != FALSE;
			const Capabilities caps = windowed ? QueryCapabilities(a_adapter) : Capabilities{};

			if (s.swapEffect == -1) {
				a_desc.SwapEffect = windowed && caps.flipDiscard ? DXGI_SWAP_EFFECT_FLIP_DISCARD : windowed && caps.flipSequential ? DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL : DXGI_SWAP_EFFECT_DISCARD;
			} else if (s.swapEffect >= 0) {
				constexpr DXGI_SWAP_EFFECT effects[] = { DXGI_SWAP_EFFECT_DISCARD, DXGI_SWAP_EFFECT_SEQUENTIAL, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, DXGI_SWAP_EFFECT_FLIP_DISCARD };
				auto effect = effects[s.swapEffect];
				if (windowed && effect == DXGI_SWAP_EFFECT_FLIP_DISCARD && !caps.flipDiscard) effect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
				if (windowed && effect == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL && !caps.flipSequential) effect = DXGI_SWAP_EFFECT_DISCARD;
				if (effect != effects[s.swapEffect]) g_log("DISPLAY_TWEAKS %s is not supported, using %s", EffectName(effects[s.swapEffect]), EffectName(effect));
				a_desc.SwapEffect = effect;
			}

			const bool flip = IsFlip(a_desc.SwapEffect);
			if (windowed) {
				if (s.tearing && flip && (!s.vsync || g_limiterOn)) {
					if (caps.tearing) a_desc.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
					else g_log("DISPLAY_TWEAKS tearing is not supported");
				}
			} else if (s.scalingMode >= 0) {
				constexpr DXGI_MODE_SCALING modes[] = { DXGI_MODE_SCALING_UNSPECIFIED, DXGI_MODE_SCALING_CENTERED, DXGI_MODE_SCALING_STRETCHED };
				a_desc.BufferDesc.Scaling = modes[s.scalingMode];
			}

			if (s.bufferCount > 0) a_desc.BufferCount = static_cast<UINT>(s.bufferCount);
			else if (s.bufferCount == 0 && flip) a_desc.BufferCount = 3;
			if (flip) {
				a_desc.SampleDesc = { 1, 0 };
				if (a_desc.BufferCount < 2) a_desc.BufferCount = 2;
			}
		}

		HRESULT WINAPI CreateDeviceHook(IDXGIAdapter* a_adapter, D3D_DRIVER_TYPE a_type, HMODULE a_software, UINT a_flags, const D3D_FEATURE_LEVEL* a_levels, UINT a_levelCount, UINT a_sdk,
			const DXGI_SWAP_CHAIN_DESC* a_desc, IDXGISwapChain** a_swapChain, ID3D11Device** a_device, D3D_FEATURE_LEVEL* a_level, ID3D11DeviceContext** a_context)
		{
			const auto original = reinterpret_cast<PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN>(g_createDevice);
			if (a_desc) tweaks::OnCreateScreen(*a_desc);
			if (!a_desc) return original(a_adapter, a_type, a_software, a_flags, a_levels, a_levelCount, a_sdk, a_desc, a_swapChain, a_device, a_level, a_context);

			// 元と同じく、呼び出し側の構造体を書き換える(ゲームは、作った後にもこの値を読む)。
			auto& desc = const_cast<DXGI_SWAP_CHAIN_DESC&>(*a_desc);
			auto  wanted = desc;
			if (!g_passive.load()) ApplyTo(wanted, a_adapter);
			const auto& rate = wanted.BufferDesc.RefreshRate;
			g_log("DISPLAY_TWEAKS swap chain %ux%u@%u windowed=%d effect=%s buffers=%u flags=0x%X vsync=%u tearing=%d", wanted.BufferDesc.Width, wanted.BufferDesc.Height,
				rate.Denominator ? rate.Numerator / rate.Denominator : 0, wanted.Windowed, EffectName(wanted.SwapEffect), wanted.BufferCount, wanted.Flags,
				g_settings.vsync ? g_settings.vsyncInterval : 0, wanted.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING ? 1 : 0);
			if (!wanted.Windowed && IsFlip(wanted.SwapEffect)) g_log("DISPLAY_TWEAKS warning: a flip model in exclusive fullscreen may cause issues");

			int     failures = TestMode("device2") ? 2 : TestMode("device") ? 1 : 0;
			HRESULT first = S_OK, hr = S_OK;
			const auto outcome = CreateScreen(desc, wanted, g_upscaled, g_screen, first, hr, [&](const DXGI_SWAP_CHAIN_DESC& a_try) {
				if (failures > 0) { --failures; return static_cast<HRESULT>(DXGI_ERROR_UNSUPPORTED); }
				return original(a_adapter, a_type, a_software, a_flags, a_levels, a_levelCount, a_sdk, &a_try, a_swapChain, a_device, a_level, a_context);
			});
			if (outcome == Created::kFallback) g_log("DISPLAY_TWEAKS creating the device failed (0x%08lX); created with the game's own settings", static_cast<unsigned long>(first));
			if (outcome == Created::kFailed) {
				g_log("DISPLAY_TWEAKS creating the device failed (0x%08lX, then 0x%08lX with the game's own settings)", static_cast<unsigned long>(first), static_cast<unsigned long>(hr));
				return hr;
			}
			g_skipTearing = 0;
			if (g_upscaled && desc.Windowed) {
				g_upscaleRect = { 0, 0, static_cast<LONG>(desc.BufferDesc.Width), static_cast<LONG>(desc.BufferDesc.Height) };
				g_upscaleWindow.store(desc.OutputWindow, std::memory_order_release);
			}
			if (a_device && a_context) CreateOsd(desc, *a_device, *a_context);
			Check("a hook was changed before the device was created");
			return hr;
		}

		// ---- ウィンドウ ----

		void LockCursorTo(HWND a_window)
		{
			RECT rect;
			if (!GetWindowRect(a_window, &rect) || !ClipCursor(&rect)) return;
			g_cursorLocked.store(true);
			if (g_passive.load()) UnlockCursor();  // 固定している間に、表示のスレッドが休止に入った
		}

		// ゲームの処理が終わった後に呼ばれる(window_hook.cpp)。
		void OnWindowMessage(HWND a_window, UINT a_message, WPARAM a_w, LPARAM)
		{
			if (a_message == WM_NCDESTROY) {
				// 同じ番号のウィンドウが後で作られても、古い大きさを返さない。
				HWND expected = a_window;
				g_upscaleWindow.compare_exchange_strong(expected, nullptr);
				UnlockCursor();
				return;
			}
			if (g_passive.load(std::memory_order_relaxed)) return;
			if (g_settings.lockCursor) {
				switch (a_message) {
				case WM_SETFOCUS:
				case WM_WINDOWPOSCHANGED:
				case WM_SIZING:
					LockCursorTo(a_window);
					break;
				case WM_ACTIVATE:
					if (LOWORD(a_w) == WA_ACTIVE && !HIWORD(a_w) && GetFocus() == a_window) LockCursorTo(a_window);
					else if (LOWORD(a_w) == WA_INACTIVE) UnlockCursor();
					break;
				case WM_KILLFOCUS:
				case WM_DESTROY:
					UnlockCursor();
					break;
				}
			}
			if (g_settings.forceMinimize && a_message == WM_KILLFOCUS) ShowWindow(a_window, SW_MINIMIZE);
		}

		bool MonitorOf(HWND a_window, bool a_primary, RECT& a_rect)
		{
			// 主モニターは、いつも座標 (0, 0) を含む。
			const auto  monitor = a_primary ? MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY) : MonitorFromWindow(a_window, MONITOR_DEFAULTTOPRIMARY);
			MONITORINFO info{};
			info.cbSize = sizeof(info);
			if (!GetMonitorInfoA(monitor, &info)) return false;
			a_rect = info.rcMonitor;
			return true;
		}

		RE::Setting* FindSetting(const char* a_name)
		{
			auto* const ini = RE::INISettingCollection::GetSingleton();
			return ini ? ini->GetSetting(a_name) : nullptr;
		}

		bool Move(HWND a_window, int a_x, int a_y, int a_width, int a_height)
		{
			if (SetWindowPos(a_window, HWND_TOP, a_x, a_y, a_width, a_height, SWP_NOSENDCHANGING | SWP_ASYNCWINDOWPOS)) return true;
			g_log("DISPLAY_TWEAKS SetWindowPos failed (error %lu)", GetLastError());
			return false;
		}

		HWND WINAPI CreateWindowHook(DWORD a_exStyle, LPCSTR a_class, LPCSTR a_name, DWORD a_style, int a_x, int a_y, int a_width, int a_height, HWND a_parent, HMENU a_menu, HINSTANCE a_instance, LPVOID a_param)
		{
			const HWND window = (*g_createWindow)(a_exStyle, a_class, a_name, a_style, a_x, a_y, a_width, a_height, a_parent, a_menu, a_instance, a_param);
			if (!window) return window;
			g_upscaled = false;
			if (g_passive.load()) return window;
			const auto& s = g_settings;
			bool        attached = false;
			if (s.lockCursor || s.forceMinimize || s.upscale) {
				const char* error = nullptr;
				attached = AttachWindow(window, &OnWindowMessage, error);
				if (!attached) g_log("DISPLAY_TWEAKS the window messages cannot be hooked (%s, error %lu)", error, GetLastError());
			}
			RECT monitor{};
			// 破棄を見届けられないウィンドウは、引き伸ばさない(古い大きさを返し続けるおそれがある)。
			if (s.upscale && attached && MonitorOf(window, s.upscalePrimaryMonitor, monitor)) {
				const auto* const x = FindSetting("iLocation X:Display");
				const auto* const y = FindSetting("iLocation Y:Display");
				const int nx = monitor.left + (x && y ? x->data.i : 0), ny = monitor.top + (x && y ? y->data.i : 0);
				const int nw = monitor.right - monitor.left, nh = monitor.bottom - monitor.top;
				if ((nx != a_x || ny != a_y || nw != a_width || nh != a_height) && Move(window, nx, ny, nw, nh)) {
					a_x = nx; a_y = ny; a_width = nw; a_height = nh;
					g_upscaled = true;
				}
			}
			if (s.autoCenter && MonitorOf(window, false, monitor)) {
				const int nx = monitor.left + (monitor.right - monitor.left - a_width) / 2, ny = monitor.top + (monitor.bottom - monitor.top - a_height) / 2;
				if ((nx != a_x || ny != a_y) && Move(window, nx, ny, a_width, a_height)) { a_x = nx; a_y = ny; }
			}
			g_log("DISPLAY_TWEAKS window (%d,%d) %dx%d stretched=%d", a_x, a_y, a_width, a_height, g_upscaled ? 1 : 0);
			return window;
		}

		// 引き伸ばしたウィンドウの大きさとして、ゲームの解像度を返す(マウスの位置などの計算に使われる)。
		BOOL WINAPI ClientRectHook(HWND a_window, LPRECT a_rect)
		{
			if (a_window && a_rect && a_window == g_upscaleWindow.load(std::memory_order_acquire)) { *a_rect = g_upscaleRect; return TRUE; }
			return (*g_getClientRect)(a_window, a_rect);
		}

		// ---- 設定とイベント ----

		// 35548 +0x632: ゲームが ini を読み終えたところ。
		void LoadPluginIniHook()
		{
			reinterpret_cast<void (*)()>(g_loadPluginIni)();
			tweaks::OnGameSettingsLoaded();
			if (g_passive.load()) return;
			if (auto* const lock = FindSetting("bLockFramerate:Display")) {
				g_oldLockFramerate = lock->data.b;
				lock->data.b = false;
				g_lockFramerate = lock;
			} else {
				g_log("DISPLAY_TWEAKS warning: bLockFramerate not found; the game's own 60 FPS limit stays");
			}
			if (g_settings.adjustGameSettings) {
				if (auto* const clamp = FindSetting("iFPSClamp:General"); clamp && clamp->data.i != 0) {
					g_log("DISPLAY_TWEAKS iFPSClamp %d -> 0", clamp->data.i);
					g_oldFpsClamp = clamp->data.i;
					clamp->data.i = 0;
					g_fpsClamp = clamp;
				}
			}
			if (g_settings.offsetX) if (auto* const x = FindSetting("iLocation X:Display")) x->data.i = g_settings.offsetX;
			if (g_settings.offsetY) if (auto* const y = FindSetting("iLocation Y:Display")) y->data.i = g_settings.offsetY;
		}

		class MenuSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				auto* const ui = RE::UI::GetSingleton();
				if (!a_event || !ui || g_passive.load(std::memory_order_relaxed)) return RE::BSEventNotifyControl::kContinue;
				const auto kind = KindOf(a_event->menuName.c_str());
				AcquireSRWLockExclusive(&g_menuLock);  // メニューの開閉のときだけ。表示のスレッドは、この鍵を使わない
				g_menuLimits.OnMenu(kind, a_event->opening, ui->GameIsPaused());
				ReleaseSRWLockExclusive(&g_menuLock);
				if (kind == MenuKind::kLoading && !a_event->opening && g_settings.menu[static_cast<int>(MenuKind::kLoading)].fps != 0.0f) {
					const int postLoad = g_settings.loadingExtraPostLoad;
					int       seconds = g_settings.loadingExtra;
					if (postLoad > 0 && g_loadState.exchange(0) == 1) seconds = postLoad;
					if (seconds > 0) g_extraUntil.store(Ticks() + seconds * g_frequency, std::memory_order_relaxed);
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		MenuSink g_menuSink;

		// ---- 書き換え ----

		// rip からの相対位置で指している場所(命令の終わり + disp32)。
		std::uintptr_t RipTarget(std::uintptr_t a_site, std::size_t a_size)
		{
			std::int32_t disp;
			std::memcpy(&disp, reinterpret_cast<const void*>(a_site + a_size - 4), 4);
			return a_site + a_size + static_cast<std::intptr_t>(disp);
		}

		// 1.5.97 の実行ファイルで確かめた、元の命令。
		constexpr std::uint8_t kFullscreen[] = { 0x0F, 0xB6, 0x05, 0xCA, 0x89, 0x85, 0x01 };  // movzx eax, [bFull Screen]
		constexpr std::uint8_t kBorderless[] = { 0x0F, 0xB6, 0x05, 0xD7, 0x89, 0x85, 0x01 };  // movzx eax, [bBorderless]
		constexpr std::uint8_t kSizeW[] = { 0x8B, 0x05, 0x55, 0x89, 0x85, 0x01 };             // mov eax, [iSize W]
		constexpr std::uint8_t kSizeH[] = { 0x8B, 0x05, 0x63, 0x89, 0x85, 0x01 };             // mov eax, [iSize H]
		constexpr std::uint8_t kRefresh[] = { 0x3C, 0x00, 0x00, 0x00 };                       // 更新周波数の上限(60)
		constexpr std::uint8_t kPresent[] = { 0x8B, 0x50, 0x30, 0x41, 0xFF, 0x51, 0x40 };     // mov edx,[rax+30h] / call [r9+40h]
		constexpr std::uint8_t kResizeBuffers[] = {
			0x45, 0x33, 0xC9, 0xC7, 0x44, 0x24, 0x28, 0x02, 0x00, 0x00, 0x00, 0x45, 0x33, 0xC0, 0x33, 0xD2, 0xC7, 0x44, 0x24, 0x20, 0x00, 0x00, 0x00, 0x00,
			0x48, 0x8B, 0x01, 0xFF, 0x50, 0x68
		};
		constexpr std::uint8_t kNoResizeBuffers[] = { 0x0F, 0x84, 0x88, 0x02, 0x00, 0x00 };   // je +288h → jmp
		constexpr std::uint8_t kNoResizeBuffersNew[] = { 0xE9, 0x89, 0x02, 0x00, 0x00, 0x90 };
		constexpr std::uint8_t kNoResizeTarget[] = { 0x0F, 0x84, 0x42, 0x01, 0x00, 0x00 };
		constexpr std::uint8_t kNoResizeTargetNew[] = { 0xE9, 0x43, 0x01, 0x00, 0x00, 0x90 };
		constexpr std::uint8_t kResizeTarget[] = { 0x48, 0x8B, 0x01, 0xFF, 0x50, 0x70 };  // mov rax,[rcx] / call [rax+70h]
		constexpr std::uint8_t kCreateWindow[] = { 0xFF, 0x15, 0x9F, 0x77, 0x79, 0x00 };
		constexpr std::uint8_t kClientRect[] = { 0xFF, 0x15, 0xE8, 0xF4, 0x79, 0x00 };
		constexpr std::uint8_t kLatency[] = { 0x02, 0x00, 0x00, 0x00 };

		// mov eax, 値。a_size に足りない分は NOP。
		void AddConstant(const char* a_label, std::uintptr_t a_site, const std::uint8_t* a_expected, std::size_t a_size, std::int32_t a_value)
		{
			std::uint8_t code[8];
			std::memset(code, 0x90, sizeof(code));
			code[0] = 0xB8;
			std::memcpy(code + 1, &a_value, 4);
			g_patches.AddBytes(a_label, a_site, a_expected, code, a_size);
		}

		void AddPatches()
		{
			const auto  at = [](std::uint64_t a_id, std::size_t a_offset = 0) { return REL::ID(a_id).address() + a_offset; };
			const auto& s = g_settings;
			auto&       p = g_patches;
			p.AddCall("ini loaded", at(35548, 0x632), at(35642), &LoadPluginIniHook, &g_loadPluginIni);
			AddConstant("fullscreen", at(35548, 0x82F), kFullscreen, sizeof(kFullscreen), s.fullscreen ? 1 : 0);
			AddConstant("borderless", at(35548, 0x83A), kBorderless, sizeof(kBorderless), s.borderless ? 1 : 0);
			if (s.width > 0) {
				AddConstant("width", at(35548, 0x845), kSizeW, sizeof(kSizeW), s.width);
				AddConstant("height", at(35548, 0x84F), kSizeH, sizeof(kSizeH), s.height);
			}
			if (s.maxRefreshRate > 0) p.AddBytes("refresh rate", at(35548, 0x871), kRefresh, &s.maxRefreshRate, 4);
			if (s.maxFrameLatency > 0) p.AddBytes("frame latency", at(75595, 0x91), kLatency, &s.maxFrameLatency, 4);
			p.AddCall("create device", at(75589, 0x2E3), at(102631), &CreateDeviceHook, &g_createDevice);
			p.AddInlineCall("resize buffers", at(75453, 0x217), kResizeBuffers, sizeof(kResizeBuffers), &ResizeBuffersHook);
			if (s.fullscreen) {
				p.AddInlineCall("resize target", at(75454, 0x10F), kResizeTarget, sizeof(kResizeTarget), &ResizeTargetHook);
			} else {
				if (s.disableBufferResize) p.AddBytes("no buffer resize", at(75453, 0x27), kNoResizeBuffers, kNoResizeBuffersNew, sizeof(kNoResizeBuffers));
				if (s.disableTargetResize) p.AddBytes("no target resize", at(75454, 0x22), kNoResizeTarget, kNoResizeTargetNew, sizeof(kNoResizeTarget));
			}
			if (s.lockCursor || s.forceMinimize || s.upscale || s.autoCenter) {
				g_createWindow = reinterpret_cast<CreateWindowExA_t*>(RipTarget(at(75591, 0x163), sizeof(kCreateWindow)));
				p.AddInlineCall("create window", at(75591, 0x163), kCreateWindow, sizeof(kCreateWindow), &CreateWindowHook);
			}
			if (s.upscale) {
				g_getClientRect = reinterpret_cast<GetClientRect_t*>(RipTarget(at(75460, 0x192), sizeof(kClientRect)));
				p.AddInlineCall("client rect", at(75460, 0x192), kClientRect, sizeof(kClientRect), &ClientRectHook);
			}
			g_renderer = at(524728);
			p.AddInlineCall("present", at(75461, 0x34), kPresent, sizeof(kPresent), &PresentHook);
		}

		std::filesystem::path PrefsPath()
		{
			auto base = TestUserDir(L"Documents");
			if (base.empty()) {
				wchar_t docs[MAX_PATH]{};
				if (FAILED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs))) return {};
				base = docs;
			}
			return base / L"My Games" / L"Skyrim Special Edition" / L"SkyrimPrefs.ini";
		}
	}

	Result Install(LogFn a_log)
	{
		g_log = a_log;
		if (GetModuleHandleW(L"SSEDisplayTweaks.dll")) { a_log("DISPLAY_TWEAKS=off (the external SSEDisplayTweaks.dll is already loaded)"); return Result::kOff; }

		IniPair    ini;
		Ini        prefs;
		const bool haveMain = ini.main.Load(L"Data\\SKSE\\Plugins\\SSEDisplayTweaks.ini");
		const bool haveCustom = ini.custom.Load(L"Data\\SKSE\\Plugins\\SSEDisplayTweaks_custom.ini");
		const bool havePrefs = prefs.Load(PrefsPath());
		g_settings = ReadSettings(ini, prefs);
		const auto& s = g_settings;
		for (const auto& w : ini.warnings) a_log("DISPLAY_TWEAKS warning: %s", w.c_str());
		a_log("DISPLAY_TWEAKS settings: ini=%d custom=%d prefs=%d fullscreen=%d borderless=%d upscale=%d vsync=%u tearing=%d limit=%.6g mode=%s max_rr=%d buffers=%d latency=%d", haveMain, haveCustom, havePrefs, s.fullscreen, s.borderless,
			s.upscale, s.vsync ? s.vsyncInterval : 0, s.tearing, s.gameLimit, s.limitMode ? "post" : "pre", s.maxRefreshRate, s.bufferCount, s.maxFrameLatency);

		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		g_frequency = f.QuadPart;
		g_gameLimitUs = LimitToUs(s.gameLimit);
		g_testRate = TestMode("rate");
		g_limiterOn = s.HasLimits();
		if (g_limiterOn) {
			g_menuLimits.Configure(s);
			a_log("DISPLAY_TWEAKS limiter: %s", g_limiter.Init() ? "high resolution timer" : "busy wait (no high resolution timer)");
			for (int i = 0; i < static_cast<int>(MenuKind::kCount); ++i)
				if (s.menu[i].fps != 0.0f) a_log("DISPLAY_TWEAKS limit (%s): %.6g%s vsync_off=%d", NameOf(static_cast<MenuKind>(i)), s.menu[i].fps, s.menu[i].fps < 0.0f ? " (disabled)" : "", s.menu[i].disableVSync);
		}

		AddPatches();
		g_displaySites = g_patches.size();
		tweaks::AddPatches(g_patches, s, a_log);
		if (!g_patches.Prepare(a_log)) { a_log("DISPLAY_TWEAKS=off (nothing was changed)"); return Result::kOff; }
		if (TestMode("write") || TestMode("corrupt")) hooks::test::InjectWriteFailure(4, TestMode("corrupt"));
		const auto state = g_patches.Commit(a_log);
		hooks::test::InjectWriteFailure(-1, false);
		switch (state) {
		case hooks::State::kApplied: break;
		case hooks::State::kNotApplied: a_log("DISPLAY_TWEAKS=off (rolled back)"); return Result::kOff;
		case hooks::State::kCorrupted: a_log("DISPLAY_TWEAKS=FAIL (cannot restore the game code)"); return Result::kCorrupted;
		}
		if (s.disableGhosting) DisableProcessWindowsGhosting();
		a_log("DISPLAY_TWEAKS=PASS (%u display and %u gameplay patches)", static_cast<unsigned>(g_displaySites), static_cast<unsigned>(g_patches.size() - g_displaySites));
		return Result::kActive;
	}

	void OnMessage(std::uint32_t a_type)
	{
		if (g_patches.state() != hooks::State::kApplied) return;
		// 値は plugins::Message と同じ(SKSE のメッセージの番号)。
		enum : std::uint32_t { kPostLoad = 0, kPostPostLoad, kPreLoadGame, kPostLoadGame, kSaveGame, kDeleteGame, kInputLoaded, kNewGame, kDataLoaded };
		static bool checkedGame = false;
		switch (a_type) {
		case kPostLoad:
		case kPostPostLoad:
		case kDataLoaded:
			Check("another module changed a hook during startup");
			if (a_type == kDataLoaded) {
				tweaks::OnDataLoaded();
				if (TestMode("passive")) GoPassive("test");
				if (TestMode("lost")) g_testLost.store(true);
			}
			break;
		case kInputLoaded:
			if (g_limiterOn) if (auto* const ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_menuSink);
			if (g_osd) if (auto* const input = RE::BSInputDeviceManager::GetSingleton()) static_cast<RE::BSTEventSource<RE::InputEvent*>*>(input)->AddEventSink(&g_keySink);
			break;
		case kPreLoadGame:
			g_loadState.store(0);
			break;
		case kPostLoadGame:
		case kNewGame:
			g_loadState.store(1);
			if (!checkedGame) { checkedGame = true; Check("another module changed a hook after startup"); }
			break;
		}
	}
#endif
}
