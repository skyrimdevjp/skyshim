#pragma once
// メインスレッドでの処理の受け付け(Skyrim LE)。Papyrus のスレッドから、画面(Scaleform)やゲームの状態を触る処理をここへ渡す。
#include <functional>

namespace skyshim::le::mainthread
{
	// ゲームの UI の処理(UIManager::ProcessEventQueue)の呼び出しと、BSTaskPool の処理の呼び出しに割り込む。
	bool Install(void (*a_log)(const char*, ...));
	// UI の処理(Scaleform を触るもの)。毎フレーム、UIManager::ProcessEventQueue のあとで実行する(SKSE 1.7.3 の Hooks_UI.cpp と同じ場所)。
	void Post(std::function<void()> a_task);
	// ゲームの状態を触る処理(SKSE の TaskInterface::AddTask、BSTaskPool の各処理)。Main::Update の中の BSTaskPool の処理のあとで
	// 実行する(SKSE 1.7.3 の Hooks_Threads.cpp と同じ場所)。ゲームのスレッドの印(TLS +0x348)が立っている間に動く。
	void PostGame(std::function<void()> a_task);
	// 毎フレーム呼ぶ関数(カメラの状態の監視など)。ゲームのループが始まる前(起動時の設置の中)に登録する。
	void AddFrameCallback(void (*a_fn)());
}
