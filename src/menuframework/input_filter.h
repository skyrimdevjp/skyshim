#pragma once
// ゲームの入力を、メニューとゲームのどちらに渡すかを決める。自作。ゲームにも CommonLib にも依存しない(tests/menuframework_test.cpp)。
// 決まり: 押したときに受け取った側が、離すまで受け取る。
//   - メニューを開く前から押していたキーは、離したことをゲームにも知らせる(押したままだと思い込ませない)。
//   - メニューで押したキーは、閉じた後も、離すまでゲームに渡さない(Esc で閉じた直後に、ゲームのメニューが開かない)。
#include <cstdint>
#include <set>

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
		// a_id は、機器とボタンの組ごとに違う番号。a_take(down) は、メニューが受け取るなら true を返す(押した、離したのときだけ呼ぶ)。
		template <class F>
		Route Button(std::uint32_t a_id, Press a_press, bool a_active, F&& a_take)
		{
			switch (a_press) {
			case Press::kDown:
				if (!a_take(true)) return Route::kGame;
				_held.insert(a_id);
				return Route::kMenu;
			case Press::kHeld:
				return a_active || _held.contains(a_id) ? Route::kMenu : Route::kGame;
			case Press::kUp:
				if (!_held.erase(a_id)) return Route::kGame;
				a_take(false);
				return Route::kMenu;
			}
			return Route::kGame;
		}

	private:
		std::set<std::uint32_t> _held;  // メニューが受け取った、押したままのボタン
	};
}
