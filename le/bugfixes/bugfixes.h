#pragma once
// 取り込んだ Bug Fixes v1(meh321 作、Skyrim LE 用の SKSE プラグイン BugFixPlugin.dll)を、Skyshim LE の中で入れる。
// 元のソースは le/bugfixes/src(plugin_header.h 以外は書き換えていない)。元の main.cpp の代わりが bugfixes.cpp。

namespace skyshim::le::bugfixes
{
	// SKSE がプラグインを読み込むのと同じ時点(WinMain の前)に呼ぶ。設定で有効な修正を入れる。
	void Install(void (*a_log)(const char*, ...));
}
