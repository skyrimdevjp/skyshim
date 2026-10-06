#pragma once
// 取り込んだ Crash Fixes v12(meh321 作、Skyrim LE 用の SKSE プラグイン CrashFixPlugin.dll)を、Skyshim LE の中で入れる。
// 元のソースは le/crashfixes/src(書き換えていない)。元の main.cpp の代わりが crashfixes.cpp。

namespace skyshim::le::crashfixes
{
	using LogFn = void (*)(const char*, ...);

	// ゲームの静的な初期化より前(プリロードの時点)に呼ぶ。元のプラグインが DllMain で入れていた修正
	// (UseOSAllocators など、メモリの割り当て処理の差し替え)を入れる。入れられなければ偽。
	bool Preload(LogFn a_log);

	// SKSE がプラグインを読み込むのと同じ時点(WinMain の前)に呼ぶ。元のプラグインが SKSEPlugin_Load で入れていた修正を入れる。
	void Install(LogFn a_log);
}
