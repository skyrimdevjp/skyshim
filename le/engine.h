#pragma once
// Skyrim LE(1.9.32)用の実行環境の中核。runtime.cpp(読み込みと WinMain の差し替え)から呼ばれる。
// アドレスは 1.9.32.0.8 の固定値(TESV.exe はベース 0x400000、ASLR 無し)。参照元は SKSE 1.7.3 のソース(docs/PROVENANCE.md)。

namespace skyshim::le::engine
{
	using LogFn = void (*)(const char*, ...);

	// 診断行(DIAG_* など)を出すか。SE 版と同じ扱い(ログのフォルダの diag.txt か、環境変数 SKYSHIM_DIAG)。
	void SetDiag(bool a_on);
	bool Diag();

	// 切り分け用のスイッチ。ログのフォルダ(Documents\My Games\Skyrim\Skyshim)に a_file があるか、環境変数 a_env があれば真。
	bool SwitchOff(const wchar_t* a_file, const wchar_t* a_env);

	// skyshim.log への出力(Init のあとで使える)。
	void Log(const char* a_fmt, ...);

	// WinMain の直前に、ゲームのメインスレッドで呼ばれる(Papyrus も Scaleform もまだ無い)。
	// 固定アドレスの検証(既知の命令の並び)と、割り込みの設置を行う。
	bool Init(LogFn a_log);
}
