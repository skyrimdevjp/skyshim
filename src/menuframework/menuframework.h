#pragma once
// SKSE Menu Framework の SDK で作ったプラグインの、設定画面を出す(docs/BUILD.md の 10.29)。1.5.97 だけ。
// ここはゲームの側(割り込み、入力、時間の停止)。画面を描くのは skyshim_menuframework.dll(host.cpp)。
#include <filesystem>
#include <vector>

namespace skyshim::menuframework
{
	using LogFn = void (*)(const char*, ...);

	enum class Result
	{
		kOff,        // 入れていない。ゲームのコードは元のまま
		kActive,
		kCorrupted,  // 元に戻せない。続けてはいけない
	};

	// プラグインの読み込みより前に、メインスレッドで 1 回だけ呼ぶ。カレントフォルダは、ゲームのフォルダ。
	// a_pluginDirs のどれかの DLL が skyshim_menuframework.dll を使っているときだけ、何かをする。
	// a_enabled が false でも、使うプラグインがあれば、その DLL は読み込む(無いと、プラグインごと読み込めない)。画面は出ない。
	Result Install(LogFn a_log, const std::filesystem::path& a_logDir, const std::vector<std::filesystem::path>& a_pluginDirs, bool a_enabled);

	bool IsActive();  // メニューが開いている(入れていなければ false)
}
