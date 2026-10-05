#pragma once

// Bug Fixes SSE 6(作者: KernalsEgg。https://github.com/KernalsEgg/SKSE64Plugins の 1.5.97 用、コミット 1183d0b)を取り込んだもの。
// ライセンスの表示が無いソースなので、作者の許可を得て取り込んだ(ユーザーが作者に確認。docs/PROVENANCE.md)。
// 対象は Skyrim SE 1.5.97 だけ。有効なときは、外部の BugFixesSSE.dll を読み込まない(同じ場所を 2 回書き換えない。runtime.cpp)。
namespace skyshim::bugfixes
{
	using LogFn = void (*)(const char*, ...);

	// 修正を入れる。SKSE がプラグインを読み込むのと同じ時点(Address Library が読めたあと、ゲーム本体の初期化の前)に、1 回だけ呼ぶ。
	// 作業フォルダはゲームのフォルダにしておく(設定ファイル Data\SKSE\Plugins\BugFixesSSE.json を相対パスで読む)。
	// 1 つでも入れたら true。
	bool Install(LogFn a_log);

	// Install が修正を入れたか。
	bool Active();

	// 診断: 4 つの修正の書き換え先の、いまの命令列をログに出す(BUG_FIXES_DIAG)。内蔵のものと、外部の BugFixesSSE.dll が
	// 書いたものを見比べるために使う(誰が書いたかに関係なく、ゲームのメモリを読む)。プラグインの読み込みのあとに呼ぶ。
	void DumpState(LogFn a_log);
}
