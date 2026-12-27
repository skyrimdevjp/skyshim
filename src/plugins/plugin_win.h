#pragma once
#include <cstddef>
#include <string>
#include <vector>

// SKSE プラグインの読み込みのうち、Win32 だけを使う部分。
// CommonLib のヘッダーと windows.h を同じファイルで取り込まないように、plugin_host.cpp から分けてある。
namespace skyshim::plugins::win
{
	// a_dir の中の *.dll のフルパスを、名前の順に並べて返す(読み込みはしない)。
	std::vector<std::wstring> ListDlls(const std::wstring& a_dir);

	// a_dir の中の目印「<名前>_preload.txt」に対応する <名前>.dll のフルパスを、名前の順に並べて返す(DLL が無い目印は除く)。
	std::vector<std::wstring> ListPreloadDlls(const std::wstring& a_dir);

	// 実行ファイルと同じフォルダの d3dx9_42.dll(SSE Engine Fixes の Part 2 などのプリローダー)が、読み込まれているか。
	bool HasPreloaderDll();

	// この DLL の取り込み表に、a_dll の名前があるか(大文字と小文字は区別しない)。DLL の中のコードは動かさない。読めなければ false。
	bool ImportsDll(const std::wstring& a_path, const char* a_dll);

	// 引数も戻り値も無い関数を、例外を捕まえて呼ぶ。戻り値: 1 = 完了、-1 = 例外。
	int CallVoid(void* a_fn);

	// DLL を読み込む。失敗したら nullptr を返し、a_error に GetLastError の値を入れる。
	void* Load(const std::wstring& a_path, unsigned long& a_error);
	void  Free(void* a_module);
	void* Export(void* a_module, const char* a_name);

	// プラグインの関数を、例外を捕まえて呼ぶ。戻り値: 1 = 真、0 = 偽、-1 = 例外。
	int CallQuery(void* a_fn, const void* a_skse, void* a_info);
	int CallLoad(void* a_fn, const void* a_skse);

	// a_module(モジュールの先頭)から、相対 32 ビットの分岐で届く範囲に、実行できるメモリを確保する。
	void* AllocNear(void* a_module, std::size_t a_size);
	void* GameModule();  // 実行ファイル
	void* SelfModule();  // skyshim.dll

	// a_ptr から a_size バイトが、読めるメモリか(確保ずみで、アクセス禁止でもガードページでもない)。
	bool IsReadable(const void* a_ptr, std::size_t a_size);

	std::string Utf8(const std::wstring& a_text);

	// a_address を含むモジュール(DLL)のファイル名(フォルダを除く)。見つからなければ "?"。
	std::string ModuleNameOf(const void* a_address);
}
