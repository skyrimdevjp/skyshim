#pragma once
// Animation Loading Fix 1.1.0(Animation Limit Crash Fix を含む。Skyrim LE 用の SKSE プラグイン)と同じ修正(Skyrim LE)。
// 元のソース(main.cpp)は SKSE と別のプラグインの枠組みに依存するので、取り込まずに、同じ書き換えを自分で書いた。
//   1. アニメーションの数の上限によるクラッシュ: 0x00BE6CB7 の movsx(0F BF)を movzx(0F B7)に変える(16 ビットの数を符号なしで読む)。
//   2. プレイヤーのアニメーションの読み込みの順序: プレイヤーの読み込みが予約されたあと、ほかのアクターの最初のアニメーションの読み込みを、
//      プレイヤーの分が終わるまで待たせる(最大で約 10 秒)。QueuedPlayer の仮想関数表(0x0107A90C)の 0x13 番と、0x00651232 の call に割り込む。

namespace skyshim::le::animfix
{
	// SKSE がプラグインを読み込むのと同じ時点(WinMain の前)に呼ぶ。
	// 止める方法: ログのフォルダに noanimfix.txt を置くか、環境変数 SKYSHIM_NO_ANIM_FIX を設定する。
	void Install(void (*a_log)(const char*, ...));
}
