#pragma once
// メインスレッドでの処理の受け付け(Skyrim LE)。Papyrus のスレッドから、画面(Scaleform)を触る処理をここへ渡す。
#include <functional>

namespace skyshim::le::mainthread
{
	// ゲームの UI の処理(UIManager::ProcessEventQueue)の呼び出しに割り込み、毎フレーム、溜まった処理を実行する。
	bool Install(void (*a_log)(const char*, ...));
	void Post(std::function<void()> a_task);
}
