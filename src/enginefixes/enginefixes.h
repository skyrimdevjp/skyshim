#pragma once

// SSE Engine Fixes 7.0.20(aers、MIT)を取り込んだもの(src/enginefixes)。Skyshim の中からは、この入口だけを使う。
// 対象は Skyrim SE 1.5.97 だけ。同じ修正を二重に入れないように、有効なときは外部の EngineFixes.dll を読み込まない(runtime.cpp)。
namespace skyshim::enginefixes
{
	using LogFn = void (*)(const char*, ...);

	// 修正を入れる。ゲームの静的な初期化より前(_initterm_e の時点。Engine Fixes のプリロードと同じ時点)に、1 回だけ呼ぶ。
	// 作業フォルダはゲームのフォルダにしておく(Address Library と設定ファイルを相対パスで読む)。
	// a_logDir は EngineFixes.log を書くフォルダ。入れたら true。
	bool Preload(LogFn a_log, const wchar_t* a_logDir);

	// Preload が修正を入れたか。
	bool Active();

	// SKSE のメッセージに当たる時点で呼ぶ(元の MessageHandler と同じ処理)。
	void OnDataLoaded();
	void OnPostLoadGame();
}
