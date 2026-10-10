// 「CustomMenu」(SKSE の UI.OpenCustomMenu に相当)。SKSE のコードは見ずに、CommonLib(MIT)の IMenu で作った。
//
// 動き:
//  - UI.OpenCustomMenu(swfPath) で、開く swf の名前を控えてから、「CustomMenu」を開く要求をゲームに送る。
//  - ゲームがメニューを作るとき(作成関数)に、控えた swf を読み込む。_global.skse は、inject.cpp の作成関数の包みが入れる。
//  - 入力(キー、マウス)は、IMenu の既定の ProcessMessage が、swf にそのまま渡す。
//  - 閉じるのは、UI.CloseCustomMenu か、swf の skse.CloseMenu("CustomMenu")。
#include "custom_menu.h"

#include "RE/Skyrim.h"

#include <mutex>

namespace skyshim::scaleform
{
	namespace
	{
		void (*g_log)(const char*, ...) = nullptr;
		std::mutex    g_mutex;
		std::string   g_swfPath;  // 次に開く swf(Interface からの相対、拡張子なし)
		std::uint32_t g_flags = 0;

		class CustomMenu : public RE::IMenu
		{
		public:
			CustomMenu(const std::string& a_swfPath, std::uint32_t a_flags)
			{
				// 深さ、フラグ、入力の区分、拡大の方法は、UIExtensions などの swf が前提にしている SKSE の CustomMenu と同じ値にする
				// (深さ 10、ゲームを止める、下のメニューを止める。ゲームパッドでないときだけカーソルを出す。縁を出さずに画面いっぱいに拡大)。
				using Flag = RE::UI_MENU_FLAGS;
				if (a_flags != 0) {
					menuFlags = static_cast<Flag>(a_flags);
				} else {
					menuFlags.set(Flag::kPausesGame, Flag::kModal);
					auto* input = RE::BSInputDeviceManager::GetSingleton();
					if (!input || !input->IsGamepadEnabled()) menuFlags.set(Flag::kUsesCursor, Flag::kUpdateUsesCursor);
				}
				depthPriority = 10;
				inputContext = Context::kMenuMode;
				auto* manager = RE::BSScaleformManager::GetSingleton();
				const bool loaded = manager && manager->LoadMovie(this, uiMovie, a_swfPath.c_str(), RE::GFxMovieView::ScaleModeType::kNoBorder);
				if (g_log) g_log("CUSTOM_MENU open swf=%s loaded=%d", a_swfPath.c_str(), loaded && uiMovie ? 1 : 0);
			}
		};

		RE::IMenu* Create()
		{
			std::string   path;
			std::uint32_t flags;
			{
				std::lock_guard l(g_mutex);
				path = g_swfPath;
				flags = g_flags;
			}
			return new CustomMenu(path, flags);
		}
	}

	bool RegisterCustomMenu(void (*a_log)(const char*, ...))
	{
		g_log = a_log;
		auto* ui = RE::UI::GetSingleton();
		if (!ui) return false;
		if (ui->menuMap.find(kCustomMenuName) != ui->menuMap.end()) {
			a_log("CUSTOM_MENU=SKIP (\"%s\" is already registered)", kCustomMenuName);
			return false;
		}
		ui->Register(kCustomMenuName, Create);
		a_log("CUSTOM_MENU=PASS registered \"%s\"", kCustomMenuName);
		return true;
	}

	void OpenCustomMenu(const std::string& a_swfPath, std::uint32_t a_flags)
	{
		auto* ui = RE::UI::GetSingleton();
		auto* queue = RE::UIMessageQueue::GetSingleton();
		if (!ui || !queue || a_swfPath.empty()) return;
		if (ui->IsMenuOpen(kCustomMenuName)) return;
		{
			std::lock_guard l(g_mutex);
			g_swfPath = a_swfPath;
			g_flags = a_flags;
		}
		queue->AddMessage(kCustomMenuName, RE::UI_MESSAGE_TYPE::kShow, nullptr);
	}

	void CloseMenu(const std::string& a_menuName)
	{
		auto* queue = RE::UIMessageQueue::GetSingleton();
		if (queue && !a_menuName.empty()) queue->AddMessage(a_menuName, RE::UI_MESSAGE_TYPE::kHide, nullptr);
	}
}
