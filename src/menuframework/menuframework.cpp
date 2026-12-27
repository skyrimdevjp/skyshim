#include "menuframework.h"

#include "../hooks/patchset.h"
#include "host_api.h"
#include "input_filter.h"
#include "../mainthread.h"
#include "menu_settings.h"
#include "../plugins/plugin_win.h"

#include "RE/Skyrim.h"
#include "REL/Relocation.h"

#include <Windows.h>

#include <string>

namespace skyshim::menuframework
{
	namespace
	{
		constexpr const char* kHostDll = "skyshim_menuframework.dll";
	}

	namespace
	{
		LogFn          g_log = nullptr;
		const HostApi* g_host = nullptr;

		// 使うプラグインがあれば、画面を描く DLL を読み込む。プラグインより先に読み込むので、プラグインの取り込み表は、この DLL につながる。
		bool LoadHost(const std::vector<std::filesystem::path>& a_pluginDirs, std::string& a_users)
		{
			for (const auto& dir : a_pluginDirs)
				for (const auto& file : plugins::win::ListDlls(dir.wstring()))
					if (plugins::win::ImportsDll(file, kHostDll)) a_users += (a_users.empty() ? "" : ", ") + plugins::win::Utf8(std::filesystem::path(file).filename().wstring());
			if (a_users.empty()) return false;
			wchar_t self[MAX_PATH]{};
			GetModuleFileNameW(static_cast<HMODULE>(plugins::win::SelfModule()), self, MAX_PATH);
			const auto    dll = std::filesystem::path(self).parent_path() / kHostDll;
			unsigned long error = 0;
			void* const   module = plugins::win::Load(dll.wstring(), error);
			if (!module) {
				g_log("MENU_FRAMEWORK=FAIL (cannot load %s, error %lu; %s cannot be loaded without it)", plugins::win::Utf8(dll.wstring()).c_str(), error, a_users.c_str());
				return false;
			}
			const auto get = reinterpret_cast<GetHostApi_t>(plugins::win::Export(module, kHostApiExport));
			g_host = get ? get() : nullptr;
			if (g_host && g_host->version != kHostApiVersion) g_host = nullptr;
			if (!g_host) g_log("MENU_FRAMEWORK=off (%s is from another version of Skyshim)", kHostDll);
			return g_host != nullptr;
		}
	}

	bool IsActive() { return g_host && g_host->IsActive(); }

#if defined(SKYRIM_SUPPORT_AE)
	Result Install(LogFn a_log, const std::filesystem::path&, const std::vector<std::filesystem::path>& a_pluginDirs, bool)
	{
		g_log = a_log;
		std::string users;
		if (LoadHost(a_pluginDirs, users)) a_log("MENU_FRAMEWORK=off (supports 1.5.97 only; the menu of %s is not shown)", users.c_str());
		return Result::kOff;
	}
#else
	namespace
	{
		MenuSettings    g_settings;
		hooks::PatchSet g_patches{ "menuframework" };
		std::uintptr_t  g_present = 0, g_dispatch = 0;
		InputFilter     g_filter;

		// ---- 表示 ----

		// 75461(表示の関数)の最初の呼び出し。この後、Display Tweaks の OSD と Present が続く。
		void PresentHook(std::uint32_t a_arg)
		{
			reinterpret_cast<void (*)(std::uint32_t)>(g_present)(a_arg);
			const auto* const r = RE::BSGraphics::Renderer::GetRendererData();
			if (!r) return;
			static const double period = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1.0 / static_cast<double>(f.QuadPart); }();
			LARGE_INTEGER now;
			QueryPerformanceCounter(&now);
			g_host->Render(reinterpret_cast<ID3D11Device*>(r->forwarder), reinterpret_cast<ID3D11DeviceContext*>(r->context),
				reinterpret_cast<ID3D11RenderTargetView*>(r->renderWindows[0].renderView), static_cast<double>(now.QuadPart) * period);
		}

		// ---- 入力 ----

		bool Take(const RE::ButtonEvent& a_event, bool a_down)
		{
			using Mouse = RE::BSWin32MouseDevice::Key;
			const auto id = a_event.idCode;
			if (a_event.GetDevice() == RE::INPUT_DEVICE::kKeyboard) return g_host->Key(id, a_down);
			if (!a_down) {  // 離したことは、もう閉じていても伝える(開いていなければ、次に開くまでに消える)
				if (a_event.GetDevice() == RE::INPUT_DEVICE::kMouse && id <= 2) g_host->MouseButton(static_cast<int>(id), false);
				else if (a_event.GetDevice() == RE::INPUT_DEVICE::kGamepad) g_host->Pad(id, false);
				return true;
			}
			if (!g_host->IsActive()) return false;
			if (a_event.GetDevice() == RE::INPUT_DEVICE::kMouse) {
				if (id <= 2) g_host->MouseButton(static_cast<int>(id), true);
				else if (id == Mouse::kWheelUp || id == Mouse::kWheelDown) g_host->MouseWheel(id == Mouse::kWheelUp ? 1.0f : -1.0f);
			} else if (a_event.GetDevice() == RE::INPUT_DEVICE::kGamepad) {
				g_host->Pad(id, true);
			}
			return true;
		}

		Route RouteOf(const RE::InputEvent& a_event)
		{
			if (const auto* const b = a_event.AsButtonEvent()) {
				const auto id = static_cast<std::uint32_t>(b->GetDevice()) << 24 | (b->idCode & 0xFFFFFF);
				const auto press = b->IsUp() ? Press::kUp : b->IsDown() ? Press::kDown : Press::kHeld;
				return g_filter.Button(id, press, g_host->IsActive(), [&](bool a_down) { return Take(*b, a_down); });
			}
			if (!g_host->IsActive()) return Route::kGame;
			switch (a_event.GetEventType()) {
			case RE::INPUT_EVENT_TYPE::kMouseMove: {
				const auto& m = static_cast<const RE::MouseMoveEvent&>(a_event);
				g_host->MouseMove(static_cast<float>(m.mouseInputX), static_cast<float>(m.mouseInputY));
				return Route::kMenu;
			}
			case RE::INPUT_EVENT_TYPE::kDeviceConnect:
				return Route::kGame;
			default:
				return Route::kMenu;
			}
		}

		// 67315(入力の処理)の中の、集めた入力を配る呼び出し。メニューのものを列から抜いて、残りをゲームに渡す。
		void DispatchHook(RE::BSTEventSource<RE::InputEvent*>* a_source, RE::InputEvent** a_events)
		{
			const auto original = reinterpret_cast<void (*)(RE::BSTEventSource<RE::InputEvent*>*, RE::InputEvent**)>(g_dispatch);
			if (!a_events || !*a_events) return original(a_source, a_events);
			// 列はゲームの持ち物なので、配り終わったら、つなぎ方を元に戻す。1 回に届く数は、ゲームの入れ物の大きさで決まっている(20)。
			constexpr std::size_t kMax = 32;
			RE::InputEvent*       all[kMax];
			std::size_t           count = 0;
			for (auto* e = *a_events; e && count < kMax; e = e->next) all[count++] = e;
			RE::InputEvent* const rest = all[count - 1]->next;
			RE::InputEvent*       head = nullptr;
			RE::InputEvent*       tail = nullptr;
			for (std::size_t i = 0; i < count; ++i) {
				if (RouteOf(*all[i]) == Route::kMenu) continue;
				(tail ? tail->next : head) = all[i];
				tail = all[i];
			}
			(tail ? tail->next : head) = rest;
			original(a_source, &head);
			for (std::size_t i = 0; i + 1 < count; ++i) all[i]->next = all[i + 1];
			all[count - 1]->next = rest;
		}

		// ---- 時間の停止とぼかし ----

		// 毎フレーム、メインスレッドで呼ばれる。開いたときに替えたものだけを、閉じたときに戻す。
		void OnFrame()
		{
			static bool active = false, froze = false, blurred = false;
			const bool  now = g_host->IsActive();
			if (now == active) return;
			active = now;
			auto* const main = RE::Main::GetSingleton();
			auto* const blur = RE::UIBlurManager::GetSingleton();
			if (now) {
				froze = g_settings.freezeTime && main && !main->freezeTime;
				if (froze) main->freezeTime = true;
				blurred = g_settings.blur && blur && blur->blurEffect;
				if (blurred) blur->IncrementBlurCount();
			} else {
				if (froze) main->freezeTime = false;
				if (blurred) blur->DecrementBlurCount();
			}
			g_log("MENU_FRAMEWORK %s (time stopped=%d, blurred=%d)", now ? "opened" : "closed", froze, blurred);
		}
	}

	Result Install(LogFn a_log, const std::filesystem::path& a_logDir, const std::vector<std::filesystem::path>& a_pluginDirs, bool a_enabled)
	{
		g_log = a_log;
		std::string users;
		if (!LoadHost(a_pluginDirs, users)) return Result::kOff;
		if (!a_enabled) { a_log("MENU_FRAMEWORK=off (nomenuframework.txt or SKYSHIM_NO_MENU_FRAMEWORK; the menu of %s is not shown)", users.c_str()); return Result::kOff; }

		std::vector<std::string> warnings;
		g_settings = ReadMenuSettings(L"Data\\SKSE\\Plugins\\SkyshimMenuFramework.ini", warnings);
		for (const auto& w : warnings) a_log("MENU_FRAMEWORK warning: %s", w.c_str());
		const auto   layout = a_logDir.empty() ? std::wstring() : (a_logDir / L"menuframework_layout.ini").wstring();
		HostSettings settings;
		settings.style = g_settings.style;
		settings.toggleKey = g_settings.toggleKey;
		settings.fontSize = g_settings.fontSize;
		settings.fontDir = L"Data\\SKSE\\Plugins\\Fonts";
		settings.layoutFile = layout.c_str();
		settings.log = a_log;
		g_host->Configure(settings);

		// 命令は、1.5.97 の実行ファイルで確かめた(docs/BUILD.md の 10.29)。
		const auto at = [](std::uint64_t a_id, std::size_t a_offset = 0) { return REL::ID(a_id).address() + a_offset; };
		g_patches.AddCall("present", at(75461, 0x9), at(101780), &PresentHook, &g_present);
		g_patches.AddCall("input", at(67315, 0x7B), at(67355), &DispatchHook, &g_dispatch);
		if (!g_patches.Prepare(a_log)) { a_log("MENU_FRAMEWORK=off (nothing was changed)"); return Result::kOff; }
		mainthread::AddFrameCallback(&OnFrame);
		switch (g_patches.Commit(a_log)) {
		case hooks::State::kApplied: break;
		case hooks::State::kNotApplied: a_log("MENU_FRAMEWORK=off (rolled back)"); return Result::kOff;
		case hooks::State::kCorrupted: a_log("MENU_FRAMEWORK=FAIL (cannot restore the game code)"); return Result::kCorrupted;
		}
		a_log("MENU_FRAMEWORK=PASS (toggle key 0x%02X; used by %s)", g_settings.toggleKey, users.c_str());
		return Result::kActive;
	}

#endif
}
