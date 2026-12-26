#pragma once
namespace skyshim::diag
{
	// 調査用: 環境変数 SKYSHIM_DUMP_MEMORY にフォルダを入れて起動すると、プラグインが全部入ったあと(メインメニュー)の
	// 実行ファイルのメモリ、中継コードなどの実行できる領域、モジュールの一覧を書く。tools/patch_diff.py で、2 回分を比べる。
	void DumpMemoryIfRequested(void (*a_log)(const char*, ...));
}
