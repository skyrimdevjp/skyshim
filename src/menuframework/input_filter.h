#pragma once
// ゲームの入力を、メニューとゲームのどちらに渡すかを決めて、配る。自作。ゲームにも CommonLib にも依存しない(tests/menuframework_test.cpp)。
// 決まり: 押したときに受け取った側が、離すまで受け取る。
//   - メニューを開く前から押していたキーは、離したことをゲームにも知らせる(押したままだと思い込ませない)。
//   - メニューで押したキーは、閉じた後も、離すまでゲームに渡さない(Esc で閉じた直後に、ゲームのメニューが開かない)。
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace skyshim::menuframework
{
	enum class Press { kDown, kHeld, kUp };
	enum class Route
	{
		kGame,  // ゲームに渡す
		kMenu,  // メニューのもの。ゲームに渡さない
	};

	class InputFilter
	{
	public:
		InputFilter() { _held.reserve(32); }

		// a_id は、機器とボタンの組ごとに違う番号。a_take(down) は、メニューが受け取るなら true を返す(押した、離したのときだけ呼ぶ)。
		template <class F>
		Route Button(std::uint32_t a_id, Press a_press, bool a_active, F&& a_take)
		{
			const auto at = std::find(_held.begin(), _held.end(), a_id);
			const bool ours = at != _held.end();
			switch (a_press) {
			case Press::kDown:
				if (a_take(true)) {
					if (!ours) _held.push_back(a_id);
					return Route::kMenu;
				}
				// 離したことが届かないまま(ウィンドウの切り替えなど)、押し直された。ここで忘れないと、ゲームには押したことだけが届き、押したままになる。
				if (ours) _held.erase(at);
				return Route::kGame;
			case Press::kHeld:
				return a_active || ours ? Route::kMenu : Route::kGame;
			case Press::kUp:
				if (!ours) return Route::kGame;
				_held.erase(at);
				a_take(false);
				return Route::kMenu;
			}
			return Route::kGame;
		}

	private:
		std::vector<std::uint32_t> _held;  // メニューが受け取った、押したままのボタン
	};

	// next でつながった入力の列から、メニューのものを抜いて、残りを配る。数に上限は無い。
	// 列は渡した側の持ち物なので、配り終わったら、こちらが替えたつながりだけを元に戻す。配った先が替えたつながりは、そのままにする。
	// 途中で例外が出ても戻し、例外はそのまま伝える。__finally を使うのは、C++ の例外でも Windows の例外(アクセス違反など)でも動くから(/EHsc では、デストラクターは C++ の例外でしか動かない)。
	template <class Event>
	class InputSplitter
	{
	public:
		InputSplitter() { _links.reserve(32); }  // ゲームの 1 回分は 20 まで。替えるつながりがこれより多いときだけ、確保し直す

		// a_route(入力) は、列の順に 1 回ずつ呼ぶ。a_deliver(先頭のアドレス) は、1 回だけ呼ぶ(a_route が例外を出したら、呼ばない)。1 つも抜かなければ、渡された列をそのまま渡す。
		template <class R, class D>
		void Run(Event** a_events, R&& a_route, D&& a_deliver)
		{
			const std::size_t begin = _links.size();  // 配った先から、また呼ばれてもよい
			__try {
				Split(a_events, a_route, a_deliver);
			} __finally {
				for (; _links.size() > begin; _links.pop_back())
					if (const Link& l = _links.back(); l.at->next == l.written) l.at->next = l.original;
			}
		}

	private:
		struct Link { Event* at; Event* original; Event* written; };

		template <class R, class D>
		void Split(Event** a_events, R& a_route, D& a_deliver)
		{
			Event*     head = *a_events;
			Event*     kept = nullptr;  // 最後に残したもの
			bool       gap = false, taken = false;
			const auto join = [&](Event* a_to) {
				if (kept) {
					_links.push_back({ kept, kept->next, a_to });
					kept->next = a_to;
				} else {
					head = a_to;
				}
				gap = false;
			};
			for (Event *e = *a_events, *next; e; e = next) {
				next = e->next;
				if (a_route(*e) == Route::kMenu) { gap = taken = true; continue; }
				if (gap) join(e);
				kept = e;
			}
			if (gap) join(nullptr);
			a_deliver(taken ? &head : a_events);
		}

		std::vector<Link> _links;
	};
}
