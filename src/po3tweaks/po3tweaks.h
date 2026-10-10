#pragma once

// powerofthree's Tweaks 1.16.0(powerofthree、MIT)を取り込んだもの(src/po3tweaks)。Skyshim の中からは、この入口だけを使う。
// 対象は Skyrim SE 1.5.97 だけ。同じ修正を二重に入れないように、有効なときは外部の po3_Tweaks.dll を読み込まない(runtime.cpp)。
namespace skyshim::po3tweaks
{
	using LogFn = void (*)(const char*, ...);

	// 元の SKSEPlugin_Load に当たる(中継メモリの確保、Papyrus とメッセージの受け口の登録)。SKSE がプラグインを読み込む時点
	// (Skyshim のプラグインの読み込みの直前)に、1 回だけ呼ぶ。修正そのものは、元と同じく PostLoad などのメッセージで入れる。
	// 作業フォルダはゲームのフォルダにしておく(設定ファイル Data/SKSE/Plugins/po3_Tweaks.ini を相対パスで読み書きする)。
	// a_logDir は po3_Tweaks.log を書くフォルダ。入れたら true。
	bool Install(LogFn a_log, const wchar_t* a_logDir);

	// Install が成功したか。
	bool Active();
}
