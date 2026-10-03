#pragma once
// 固定アドレスへの割り込みの書き込み(Skyrim LE)。
#include <cstdint>

namespace skyshim::le::hook
{
	// a_site の call(E8 rel32)の飛び先が a_expectedTarget であることを確かめてから、a_newTarget に書き換える。
	// 結果は "<a_tag>=PASS/FAIL ..." でログに出す。
	bool WriteCall(std::uintptr_t a_site, std::uintptr_t a_expectedTarget, std::uintptr_t a_newTarget, const char* a_tag, void (*a_log)(const char*, ...));
}
