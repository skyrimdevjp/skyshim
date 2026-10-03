#pragma once
// MOD の翻訳ファイル(Interface\Translations\<プラグイン名>_<言語>.txt)の読み込み(Skyrim LE)。
namespace skyshim::le::translation
{
	// GFxLoader の構築(0x0069D1D0 + 0x7D7 の call)に割り込み、構築の直後に読み込む(SKSE 1.7.3 の ScaleformLoader.cpp と同じ)。
	bool Install(void (*a_log)(const char*, ...));
}
