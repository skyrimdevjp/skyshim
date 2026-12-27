#pragma once
// 試験用: 環境変数 SKYSHIM_USER_DIR にフォルダを入れて起動すると、利用者の「ドキュメント」と「AppData\Local」の代わりに、
// <フォルダ>\Documents と <フォルダ>\AppData を使う(利用者の ini、セーブ、co-save、ログ、plugins.txt に触れずに自動の試験を動かす)。
// Skyshim の中で、利用者のフォルダを調べる所は、全部、先にこれを見る。ゲーム本体の分は、runtime.cpp が差し替える。
#include <cstdlib>
#include <filesystem>
#include <string>

namespace skyshim
{
	// a_name は L"Documents" か L"AppData"。環境変数が無ければ、空のパス。
	inline std::filesystem::path TestUserDir(const wchar_t* a_name)
	{
		wchar_t*    value = nullptr;
		std::size_t size = 0;
		if (_wdupenv_s(&value, &size, L"SKYSHIM_USER_DIR") != 0 || !value) return {};
		const std::filesystem::path dir = *value ? std::filesystem::path(value) / a_name : std::filesystem::path();
		std::free(value);
		return dir;
	}

	// 試験用のフォルダを使っているとき、a_module(プラグインの DLL)が「ドキュメント」と「AppData\Local」を調べる関数も差し替える
	// (プラグインのログや設定が、利用者のフォルダに書かれないように)。使っていなければ、何もしない。runtime.cpp にある。
	void RedirectUserDir(void* a_module);
}
