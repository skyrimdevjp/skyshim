// Skyrim LE(1.9.32)用の実行環境の中核。WinMain の前に、固定アドレスの検証と、割り込みの設置を行う。
#include "engine.h"
#include "animfix.h"
#include "bugfixes/bugfixes.h"
#include "crashfixes/crashfixes.h"
#include "events/events.h"
#include "loadgamefix.h"
#include "mainthread.h"
#include "papyrus/register.h"
#include "plugins/plugin_host.h"
#include "preload.h"
#include "scaleform/extend_data.h"
#include "scaleform/inject.h"
#include "translation.h"

#include <windows.h>
#include <shlobj.h>
#include <filesystem>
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

	namespace
	{
		// 止める方法: ログのフォルダに nobugfixes.txt を置くか、環境変数 SKYSHIM_NO_BUG_FIXES を設定する
		// (そのときは、外部の BugFixPlugin.dll が今までどおり読み込まれる)。SE 版の Bug Fixes SSE と同じ名前。
		void InstallBugFixes(LogFn a_log)
		{
			if (SwitchOff(L"nobugfixes.txt", L"SKYSHIM_NO_BUG_FIXES")) {
				a_log("BUG_FIXES=off (nobugfixes.txt or SKYSHIM_NO_BUG_FIXES)");
				return;
			}
			bugfixes::Install(a_log);
			plugins::SetSkipped(L"BugFixPlugin.dll", "built-in Bug Fixes is active");
		}
	}

	bool SwitchOff(const wchar_t* a_file, const wchar_t* a_env)
	{
		wchar_t         docs[MAX_PATH]{};
		std::error_code ec;
		const bool offFile = SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs)) &&
			std::filesystem::exists(std::filesystem::path(docs) / L"My Games" / L"Skyrim" / L"Skyshim" / a_file, ec);
		return offFile || GetEnvironmentVariableW(a_env, nullptr, 0) != 0;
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
		// 以下の noscaleforminject.txt、notranslations.txt、noextenddata.txt は、問題の切り分け用(SkyUI ありの NewGame のクラッシュ)。
		if (SwitchOff(L"noscaleforminject.txt", L"SKYSHIM_NO_SCALEFORM_INJECT")) a_log("SCALEFORM_HOOK=off (noscaleforminject.txt)");
		else scaleform::Install(a_log);
		// 段階 L4: メインスレッドでの処理(UI.Invoke* など)、イベントの受け口、翻訳の読み込み。
		mainthread::Install(a_log);
		// Load Game CTD Fix の代わり(メニューの開閉とロードのメッセージを受け取るので、events::Install と plugins::LoadAll の前に登録する)。
		loadgamefix::Install(a_log);
		events::Install(a_log);
		if (SwitchOff(L"notranslations.txt", L"SKYSHIM_NO_TRANSLATIONS")) a_log("TRANSLATION_HOOK=off (notranslations.txt)");
		else translation::Install(a_log);
		// 段階 L5: 一覧の項目への拡張データの付与、コンテナの分類、マップのホイール。
		if (SwitchOff(L"noextenddata.txt", L"SKYSHIM_NO_EXTEND_DATA")) a_log("EXTEND_DATA_HOOKS=off (noextenddata.txt)");
		else scaleform::InstallExtendData(a_log);
		// 取り込んだ Crash Fixes v12 の残りの修正(元のプラグインの SKSEPlugin_Load と同じ時点)。
		// 初期化前の修正(preload.cpp)を入れられたときだけ入れ、外部の CrashFixPlugin.dll は読み込まない。
		if (preload::CrashFixesActive()) {
			crashfixes::Install(a_log);
			plugins::SetSkipped(L"CrashFixPlugin.dll", "built-in Crash Fixes is active");
		}
		// 取り込んだ Bug Fixes v1(元のプラグインの SKSEPlugin_Load と同じ時点)。外部の BugFixPlugin.dll は読み込まない。
		InstallBugFixes(a_log);
		// Animation Loading Fix 1.1.0(Animation Limit Crash Fix を含む)と同じ修正。
		animfix::Install(a_log);
		// SKSE プラグイン(Data\SKSE\Plugins の DLL)。SKSE と同じく、割り込みの設置のあとで読み込む。
		plugins::LoadAll(a_log);
		return true;
	}
}
