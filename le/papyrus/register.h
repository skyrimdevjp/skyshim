#pragma once
// Papyrus のネイティブ関数の登録(Skyrim LE)。WinMain の前に Install を呼ぶ。
namespace skyshim::le::papyrus
{
	bool Install(void (*a_log)(const char*, ...));
}
