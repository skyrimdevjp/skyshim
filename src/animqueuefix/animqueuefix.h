#pragma once

// Animation Queue Fix(作者: Ersh。GPL-3.0、https://github.com/ersh1/AnimationQueueFix)と同じ働きを、自作で入れる。
// 元のコードは写していない(Skyshim は GPL ではないため。働きと書き換え先だけを確かめて書いた。docs/PROVENANCE.md)。
// 働き: アニメーションのファイル(.hkx)の読み込みを頼む処理のあとで、アニメーションのファイルの管理の待ち行列を進める。
// 元のゲームは、待ち行列が進む機会が少なく、読み込みが詰まって、アニメーションが遅れたり止まったりすることがある。
// 対象は 1.5.97(SE 用のビルド)と 1.7.104(AE 用のビルド)。書き換え先は両方の実行ファイルで確かめた(docs/BUILD.md の 10.18)。
namespace skyshim::animqueuefix
{
	using LogFn = void (*)(const char*, ...);

	// 書き換えを入れる。SKSE がプラグインを読み込むのと同じ時点に、1 回だけ呼ぶ。入れたら true。
	bool Install(LogFn a_log);
}
