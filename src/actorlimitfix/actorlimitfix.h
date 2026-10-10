#pragma once

// Actor Limit Fix 5(KernalsEgg。作者の許可を得て取り込んだもの)。src/actorlimitfix/ActorLimitFix と、作者の共通ライブラリ src/kernalsegg_shared/Shared。
// 元の SKSE プラグインの入口(SKSEPlugin_Query、SKSEPlugin_Load)を、Skyshim の内蔵のプラグインとして登録する(plugins::AddInternalPlugin)。
// 対象は Skyrim SE 1.5.97 だけ。
namespace skyshim::actorlimitfix
{
	using LogFn = void (*)(const char*, ...);

	// skyshim.dll と同じフォルダの skyshim_kernalsegg.dll を読み込み、内蔵のプラグインとして登録する。プラグインの読み込み(plugins::LoadAll)より前に呼ぶ。
	// ログ(ActorLimitFix.log)は Skyshim のログのフォルダに書く(skyshim_kernalsegg.dll が決める。第 2 引数は使わない)。
	bool Register(LogFn a_log, const wchar_t* a_logDir);
}
