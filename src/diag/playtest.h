#pragma once
// 試験用: 環境変数 SKYSHIM_PLAYTEST を付けて起動すると、ゲームの中の入力の列にキーとマウスの動きを足して、歩く、自由カメラ、地図、錠前、会話、戦闘を順に行い、
// 1 秒あたりの速さをログに書く。Windows のキー入力は使わないので、背面でも動き、ほかのウィンドウには影響しない。
// 内蔵の Display Tweaks が無くても動く(外部の版と比べるため)。SKYSHIM_USER_DIR を使っているときだけ動く。
namespace skyshim::diag
{
	using LogFn = void (*)(const char*, ...);
	void StartPlayTestIfRequested(LogFn a_log);  // メインメニューが開いた後に、メインスレッドで呼ぶ
}
