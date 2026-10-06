#pragma once
// ゲームの静的な初期化より前に行う処理(Skyrim LE)。runtime.cpp の GetCommandLineA の割り込みから、1 回だけ呼ばれる。
//   1. SKSE のメモリーの設定(SKSE.ini の [Memory]。SKSE 1.7.3 の Hooks_Memory と同じ書き換え)。
//   2. 取り込んだ Crash Fixes v12 の、初期化前に入れる修正(le/crashfixes)。
//   3. SKSE プラグインのプリロード(SKSE Plugin Preloader と同じ。「<名前>_preload.txt」がある <名前>.dll を LoadLibrary する)。

namespace skyshim::le::preload
{
	using LogFn = void (*)(const char*, ...);

	void Run(LogFn a_log);

	// 取り込んだ Crash Fixes が有効か(Run のあとで分かる)。有効なら、外部の CrashFixPlugin.dll は読み込まない。
	bool CrashFixesActive();
}
