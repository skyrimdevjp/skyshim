#pragma once

// 自動の確認(SKYSHIM_SELFTEST_PAPYRUS)で、SKSE の関数を Papyrus の VM を通して呼ぶ(selftest_papyrus.cpp)。
namespace skyshim::selftest
{
	// 自動の確認のスレッドから呼ぶ(結果を待つので、メインスレッドからは呼ばない)。結果は "SELFTEST papyrus ..." の行。
	void RunPapyrusChecks(void (*a_log)(const char*, ...));
}
