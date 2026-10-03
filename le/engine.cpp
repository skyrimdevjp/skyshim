// Skyrim LE(1.9.32)用の実行環境の中核。WinMain の前に、固定アドレスの検証と、割り込みの設置を行う。
#include "engine.h"
#include "events/events.h"
#include "mainthread.h"
#include "papyrus/register.h"
#include "plugins/plugin_host.h"
#include "scaleform/extend_data.h"
#include "scaleform/inject.h"
#include "translation.h"

#include <windows.h>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace skyshim::le::engine
{
	namespace
	{
		bool  g_diag = false;
		LogFn g_log = nullptr;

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

	void Log(const char* a_fmt, ...)
	{
		if (!g_log) return;
		char buf[1024];
		va_list a;
		va_start(a, a_fmt);
		vsnprintf(buf, sizeof(buf), a_fmt, a);
		va_end(a);
		g_log("%s", buf);
	}

	bool Init(LogFn a_log)
	{
		g_log = a_log;
		// 既知の場所(SKSE 1.7.3 の固定アドレス)がこの実行ファイルにあるかを確かめる。
		// WinMain の呼び出し(0x00F56831)が call(E8)であることを見る。各割り込みは、設置時にそれぞれの場所の命令も確かめる。
		const unsigned char call = 0xE8;
		const bool winMainCall = BytesAre(0x00F56831, &call, 1);
		a_log("KNOWN_ADDRESS_CHECK=%s (call WinMain at 0x00F56831 is E8: %d)", winMainCall ? "PASS" : "FAIL", winMainCall ? 1 : 0);
		if (!winMainCall) return false;

		// 段階 L2: Papyrus のネイティブ関数の登録(ゲームの登録処理への割り込み)。
		papyrus::Install(a_log);
		// 段階 L3: _global.skse の注入(SWF の読み込み時)。
		scaleform::Install(a_log);
		// 段階 L4: メインスレッドでの処理(UI.Invoke* など)、イベントの受け口、翻訳の読み込み。
		mainthread::Install(a_log);
		events::Install(a_log);
		translation::Install(a_log);
		// 段階 L5: 一覧の項目への拡張データの付与、コンテナの分類、マップのホイール。
		scaleform::InstallExtendData(a_log);
		// SKSE プラグイン(Data\SKSE\Plugins の DLL)。SKSE と同じく、割り込みの設置のあとで読み込む。
		plugins::LoadAll(a_log);
		return true;
	}
}
