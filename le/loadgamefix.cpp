// Load Game CTD Fix の代わり(Skyrim LE)。loadgamefix.h を参照。
#include "loadgamefix.h"

#include "events/events.h"
#include "plugins/plugin_host.h"

#include <windows.h>
#include <shlobj.h>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <mutex>

namespace skyshim::le::loadgamefix
{
	namespace
	{
		void (*g_log)(const char*, ...) = nullptr;
		std::mutex g_mutex;
		DWORD_PTR  g_savedMask = 0;    // 固定する前のプロセスのマスク(0 = 固定していない)
		bool       g_loadingMenu = false;  // ロード画面が開いているか

		// 1 コアに固定する。固定するのは、いまのマスクのうち最も小さい番号のコア(普通は 0x00000001)。
		void Pin()
		{
			std::lock_guard l(g_mutex);
			if (g_savedMask) return;
			DWORD_PTR process = 0, system = 0;
			if (!GetProcessAffinityMask(GetCurrentProcess(), &process, &system) || !process) {
				g_log("LOAD_GAME_FIX pin FAIL (GetProcessAffinityMask error %lu)", GetLastError());
				return;
			}
			const DWORD_PTR one = process & (~process + 1);  // 最も下の 1 ビット
			if (one == process) { g_log("LOAD_GAME_FIX pin skipped (already one core: %08lX)", static_cast<unsigned long>(process)); return; }
			if (!SetProcessAffinityMask(GetCurrentProcess(), one)) {
				g_log("LOAD_GAME_FIX pin FAIL (SetProcessAffinityMask error %lu)", GetLastError());
				return;
			}
			g_savedMask = process;
			g_log("LOAD_GAME_FIX pinned to %08lX (was %08lX)", static_cast<unsigned long>(one), static_cast<unsigned long>(process));
		}

		void Restore(const char* a_why)
		{
			std::lock_guard l(g_mutex);
			if (!g_savedMask) return;
			if (!SetProcessAffinityMask(GetCurrentProcess(), g_savedMask)) {
				g_log("LOAD_GAME_FIX restore FAIL (SetProcessAffinityMask error %lu; will retry)", GetLastError());
				return;
			}
			g_log("LOAD_GAME_FIX restored %08lX (%s)", static_cast<unsigned long>(g_savedMask), a_why);
			g_savedMask = 0;
		}

		void OnMessage(std::uint32_t a_type, void* a_data)
		{
			if (a_type == plugins::kMessage_PreLoadGame) {
				Pin();
			} else if (a_type == plugins::kMessage_PostLoadGame) {
				// ロード画面が出ていないなら、ここで戻す(閉じる通知が来ず、1 コアのまま残るのを防ぐ)。
				// 普通は、ロード画面が開いた状態でここに来て、画面が閉じるまで固定を続ける。
				const bool ok = reinterpret_cast<std::uintptr_t>(a_data) != 0;
				g_log("LOAD_GAME_FIX post load (ok=%d, Loading Menu open=%d)", ok ? 1 : 0, g_loadingMenu ? 1 : 0);
				if (!g_loadingMenu) Restore(ok ? "no Loading Menu after the load" : "load failed");
			}
		}

		void OnMenu(const char* a_menu, bool a_opening)
		{
			if (std::strcmp(a_menu, "Loading Menu") != 0) return;
			g_loadingMenu = a_opening;
			if (!a_opening) Restore("Loading Menu closed");
		}
	}

	void Install(void (*a_log)(const char*, ...))
	{
		g_log = a_log;
		wchar_t docs[MAX_PATH]{};
		std::error_code ec;
		const bool offFile = SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs)) &&
			std::filesystem::exists(std::filesystem::path(docs) / L"My Games" / L"Skyrim" / L"Skyshim" / L"noloadgamefix.txt", ec);
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_LOAD_GAME_FIX", nullptr, 0) != 0;
		if (offFile || offEnv) {
			a_log("LOAD_GAME_FIX=off (noloadgamefix.txt=%d SKYSHIM_NO_LOAD_GAME_FIX=%d)", offFile ? 1 : 0, offEnv ? 1 : 0);
			return;
		}
		plugins::AddInternalListener(&OnMessage);
		events::AddMenuListener(&OnMenu);
		plugins::SetSkipped(L"LoadGameFix.dll", "built-in Load Game CTD Fix is active");
		a_log("LOAD_GAME_FIX=on (one CPU core from the start of a save load until the Loading Menu closes)");
	}
}
