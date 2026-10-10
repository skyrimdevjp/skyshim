#pragma once

#include <cstdint>
#include <string>

namespace RE
{
	class GFxMovieView;
	class GFxValue;
	class TESForm;
}

// 「CustomMenu」という名前のメニュー(SKSE の UI.OpenCustomMenu に相当)。MOD の swf(Interface フォルダのファイル)をメニューとして開く。
// UIExtensions(と、それを使う AddItemMenuSE)が使う。
namespace skyshim::scaleform
{
	inline constexpr const char* kCustomMenuName = "CustomMenu";

	// ゲームのメニューの一覧に「CustomMenu」を加える。InstallMenuWrappers より先に呼ぶ(このメニューにも _global.skse を入れるため)。
	bool RegisterCustomMenu(void (*a_log)(const char*, ...));

	// Interface\<a_swfPath>.swf(拡張子なし)でメニューを開く。すでに開いているときは何もしない(同時に 1 つだけ。SKSE と同じ)。
	// a_flags: 0 なら既定(SKSE と同じ。ゲームを止め、ゲームパッドでないときはカーソルを出す)。0 以外なら、メニューのフラグとしてそのまま使う。
	void OpenCustomMenu(const std::string& a_swfPath, std::uint32_t a_flags);
	// 指定した名前のメニューを閉じる(閉じる処理は、ゲームがメインスレッドで行う)。
	void CloseMenu(const std::string& a_menuName);

	// フォームの情報(formType、formId、名前、SkyUI が読む拡張データ)を、ActionScript のオブジェクトに足す。
	// UI.InvokeForm と skse.ExtendForm が使う。実装は extend_data.cpp。
	void FillFormData(RE::GFxMovieView* a_view, RE::GFxValue& a_obj, RE::TESForm* a_form);
}
