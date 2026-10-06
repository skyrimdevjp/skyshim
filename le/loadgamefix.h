#pragma once
// Load Game CTD Fix の代わり(Skyrim LE)。セーブのロードの間だけ、ゲームのプロセスを 1 つの CPU コアに固定する。
//   1. セーブのロードの開始(SKSE の kMessage_PreLoadGame と同じ場所)で、SetProcessAffinityMask で 1 コアだけにする。
//   2. ロード画面(Loading Menu)が閉じたら、元のマスクに戻す。ロードの直後にロード画面が出ていなければ(失敗など)、そこで戻す。
// 複数のスレッドが読み込みの順序を競って起きる問題(Foot IK など)を、読み込みの間だけ避ける。

namespace skyshim::le::loadgamefix
{
	// engine::Init から、events::Install と plugins::LoadAll の前に呼ぶ。
	// 止める方法: ログのフォルダに noloadgamefix.txt を置くか、環境変数 SKYSHIM_NO_LOAD_GAME_FIX を設定する
	// (そのときは、外部の LoadGameFix.dll が今までどおり読み込まれる)。
	void Install(void (*a_log)(const char*, ...));
}
