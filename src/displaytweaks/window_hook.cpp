#include "window_hook.h"

#include <array>
#include <atomic>

namespace skyshim::displaytweaks
{
	namespace
	{
		struct Slot
		{
			std::atomic<HWND>    window{ nullptr };
			std::atomic<WNDPROC> original{ nullptr };
		};

		// ゲームのウィンドウは 1 つ。作り直しの途中で、2 つになることがある。
		std::array<Slot, 8>        g_slots;
		std::atomic<WindowHandler> g_handler{ nullptr };

		Slot* Find(HWND a_window)
		{
			for (auto& s : g_slots) if (s.window.load(std::memory_order_acquire) == a_window) return &s;
			return nullptr;
		}

		LRESULT CALLBACK Proc(HWND a_window, UINT a_message, WPARAM a_w, LPARAM a_l)
		{
			auto* const   slot = Find(a_window);
			const WNDPROC original = slot ? slot->original.load(std::memory_order_relaxed) : nullptr;
			const auto    handler = g_handler.load(std::memory_order_relaxed);
			// 外れた後に、ほかの MOD がこちらを呼ぶことがある。元の処理はもう終わっているので、Windows の既定の処理だけをする。
			if (!original) return DefWindowProcA(a_window, a_message, a_w, a_l);
			if (a_message == WM_NCDESTROY) {
				// 最後のメッセージ。同じ番号のウィンドウが後で作られても、古い情報を使わないように、先に外す。
				// 上にほかの MOD が重なっているときは、その割り込みを消さない。
				if (reinterpret_cast<WNDPROC>(GetWindowLongPtrA(a_window, GWLP_WNDPROC)) == &Proc) SetWindowLongPtrA(a_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(original));
				slot->window.store(nullptr, std::memory_order_release);
			}
			const LRESULT result = CallWindowProcA(original, a_window, a_message, a_w, a_l);
			if (handler) handler(a_window, a_message, a_w, a_l);
			return result;
		}
	}

	bool AttachWindow(HWND a_window, WindowHandler a_handler, const char*& a_error)
	{
		a_error = nullptr;
		if (!IsWindow(a_window) || GetWindowThreadProcessId(a_window, nullptr) != GetCurrentThreadId()) { a_error = "not a window of this thread"; return false; }
		const auto current = reinterpret_cast<WNDPROC>(GetWindowLongPtrA(a_window, GWLP_WNDPROC));
		if (!current) { a_error = "cannot read the window procedure"; return false; }
		auto* slot = Find(a_window);
		if (current == &Proc) {
			if (!slot) { a_error = "the original window procedure is lost"; return false; }
			return true;
		}
		// 番号が同じで、処理が違う。破棄を見届けられなかった古いウィンドウか、こちらの上にほかの MOD が重なっている。
		// 後のほうなら、重ねるとお互いを呼び続けるので、元の処理が同じ(=新しいウィンドウ)と分かるときだけ付け直す。
		if (slot && slot->original.load(std::memory_order_relaxed) != current) { a_error = "another module replaced the window procedure"; return false; }
		if (!slot) slot = Find(nullptr);
		if (!slot) for (auto& s : g_slots) if (!IsWindow(s.window.load(std::memory_order_relaxed))) { slot = &s; break; }
		if (!slot) { a_error = "too many windows"; return false; }

		slot->window.store(nullptr, std::memory_order_release);
		slot->original.store(current, std::memory_order_relaxed);
		g_handler.store(a_handler, std::memory_order_relaxed);
		slot->window.store(a_window, std::memory_order_release);  // 差し替えた直後のメッセージに備えて、先に入れておく
		SetLastError(0);
		if (!SetWindowLongPtrA(a_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&Proc)) && GetLastError() != 0) {
			slot->window.store(nullptr, std::memory_order_release);
			a_error = "cannot replace the window procedure";
			return false;
		}
		return true;
	}

	bool IsAttached(HWND a_window) { return a_window && Find(a_window) != nullptr; }
}
