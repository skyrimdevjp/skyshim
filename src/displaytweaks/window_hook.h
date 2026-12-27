#pragma once
// ウィンドウのメッセージの割り込み。元の WNDPROC を、ウィンドウごとに持つ(作り直し、破棄、ほかの MOD が重ねた割り込みに備える)。
// 0.5.12 の window.cpp は、1 つのグローバル変数に持つ。ここは自作。ゲームにも CommonLib にも依存しない(tests/displaytweaks_test.cpp で確かめる)。
#include <Windows.h>

namespace skyshim::displaytweaks
{
	// 元の処理が終わった後に呼ばれる。WM_NCDESTROY のときは、a_window をもう操作してはいけない(同じウィンドウかを比べるだけ)。
	using WindowHandler = void (*)(HWND a_window, UINT a_message, WPARAM a_w, LPARAM a_l);

	// 作ったばかりのウィンドウに、作ったスレッドで割り込む。false なら、何も変えていない(理由は a_error)。
	// 既に割り込んでいれば、重ねずに true。割り込みは、ウィンドウの破棄(WM_NCDESTROY)で外れる。
	bool AttachWindow(HWND a_window, WindowHandler a_handler, const char*& a_error);
	bool IsAttached(HWND a_window);
}
