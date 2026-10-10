#pragma once

// Scrambled Bugs 17(KernalsEgg。作者の許可を得て取り込んだもの)。src/scrambledbugs/ScrambledBugs と、それが使う作者の共通ライブラリ src/kernalsegg_shared/Shared。どちらも skyshim_kernalsegg.dll に入る。
// 元の SKSE プラグインの入口(SKSEPlugin_Query、SKSEPlugin_Load)を、Skyshim の内蔵のプラグインとして登録する(plugins::AddInternalPlugin)。
// SKSE の機能(co-save など)は、DLL のプラグインと同じく Skyshim の SKSE のインターフェイスを通して使う。対象は Skyrim SE 1.5.97 だけ。
namespace skyshim::scrambledbugs
{
	using LogFn = void (*)(const char*, ...);

	// skyshim.dll と同じフォルダの skyshim_kernalsegg.dll を読み込み、内蔵のプラグインとして登録する。プラグインの読み込み(plugins::LoadAll)より前に呼ぶ。
	// ログ(ScrambledBugs.log)は Skyshim のログのフォルダに書く(skyshim_kernalsegg.dll が決める。第 2 引数は使わない)。
	// 登録したら true。修正そのものは、LoadAll の中で元と同じ手順(SKSEPlugin_Load)で入る。
	bool Register(LogFn a_log, const wchar_t* a_logDir);
}
