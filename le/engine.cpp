// Skyrim LE(1.9.32)用の実行環境の中核。段階 L1 では、固定アドレスの検証だけを行う。
#include "engine.h"
#include "papyrus/register.h"
#include "scaleform/inject.h"

#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace skyshim::le::engine
{
	namespace
	{
		bool g_diag = false;

		// 指定したアドレスのバイト列が、期待どおりか(固定アドレスの検証。読めなければ偽)。
		bool BytesAre(std::uintptr_t a_addr, const unsigned char* a_expect, std::size_t a_len)
		{
			__try {
				const auto* p = reinterpret_cast<const unsigned char*>(a_addr);
				for (std::size_t i = 0; i < a_len; ++i)
					if (p[i] != a_expect[i]) return false;
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}
	}

	void SetDiag(bool a_on) { g_diag = a_on; }
	bool Diag() { return g_diag; }

	bool Init(LogFn a_log)
	{
		// 既知の場所(SKSE 1.7.3 の固定アドレス)がこの実行ファイルにあるかを確かめる。
		// 0x008F9720: RegisterPapyrusFunctions(ゲームが Papyrus のネイティブ関数を登録する関数)。先頭は push ebp; mov ebp, esp ではなく、
		// 関数ごとに違うので、ここでは「読める」ことと、WinMain の呼び出し(0x00F56831)が call(E8)であることだけを見る。
		const unsigned char call = 0xE8;
		const bool winMainCall = BytesAre(0x00F56831, &call, 1);
		a_log("KNOWN_ADDRESS_CHECK=%s (call WinMain at 0x00F56831 is E8: %d)", winMainCall ? "PASS" : "FAIL", winMainCall ? 1 : 0);
		if (!winMainCall) return false;

		// 段階 L2: Papyrus のネイティブ関数の登録(ゲームの登録処理への割り込み)。
		papyrus::Install(a_log);
		// 段階 L3: _global.skse の注入(SWF の読み込み時)。
		scaleform::Install(a_log);
		return true;
	}
}
