// Animation Loading Fix 1.1.0 と同じ修正(Skyrim LE)。animfix.h を参照。
// 書き換え先と処理の流れは、元のソース(AnimationLoadingFix 1.1.0 の main.cpp)と同じ。
// 元と違い、書き換える前に、その場所の値が想定どおりかを確かめ、違えばその修正は入れない。
#include "animfix.h"

#include "game/types.h"
#include "hook.h"
#include "plugins/plugin_host.h"

#include <windows.h>
#include <shlobj.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>

namespace skyshim::le::animfix
{
	using namespace skyshim::le::game;

	namespace
	{
		void (*g_log)(const char*, ...) = nullptr;

		constexpr std::uintptr_t kMovsxSite = 0x00BE6CB7;       // 0F BF(movsx)→ 0F B7(movzx)
		constexpr std::uintptr_t kQueuedPlayerVtbl = 0x0107A90C;  // QueuedPlayer の仮想関数表
		constexpr std::uintptr_t kQueueTaskSlot = kQueuedPlayerVtbl + 0x13 * 4;
		constexpr std::uintptr_t kLoadCallSite = 0x00651232;    // call 0x00650D20(IAnimationGraphManagerHolder の読み込み)
		constexpr std::uintptr_t kLoadFn = 0x00650D20;
		constexpr std::uintptr_t kThePlayer = 0x01B2E8E4;       // PlayerCharacter**(SKSE 1.7.3 の g_thePlayer)

		std::atomic<bool> g_queuedPlayer{ false };
		std::atomic<bool> g_loaded{ false };
		std::uintptr_t    g_origQueueTask = 0;

		bool InImage(std::uintptr_t a_addr)
		{
			const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
			const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
			return a_addr >= base && a_addr < base + nt->OptionalHeader.SizeOfImage;
		}

		bool Write(std::uintptr_t a_addr, const void* a_data, std::size_t a_len)
		{
			DWORD old;
			if (!VirtualProtect(reinterpret_cast<void*>(a_addr), a_len, PAGE_EXECUTE_READWRITE, &old)) return false;
			std::memcpy(reinterpret_cast<void*>(a_addr), a_data, a_len);
			VirtualProtect(reinterpret_cast<void*>(a_addr), a_len, old, &old);
			FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(a_addr), a_len);
			return true;
		}

		// QueuedPlayer の 0x13 番の仮想関数(読み込みの予約)。プレイヤーの読み込みが予約されたことを記録してから、元の関数を呼ぶ。
		void __fastcall QueueTask_Hook(void* a_self, void*)
		{
			g_queuedPlayer = true;
			(reinterpret_cast<Dummy*>(a_self)->*MemberFn<void (Dummy::*)()>(g_origQueueTask))();
		}

		// IAnimationGraphManagerHolder の読み込み(0x00650D20)の呼び出し。this は TESObjectREFR の +0x20。
		// 最初の 1 回は、プレイヤーの読み込みが予約されていて、呼んだのがプレイヤーでなければ、プレイヤーの分が終わるまで待つ。
		bool __fastcall Load_Hook(void* a_self, void*, std::uint32_t a_arg)
		{
			const auto original = [&] { return (reinterpret_cast<Dummy*>(a_self)->*MemberFn<bool (Dummy::*)(std::uint32_t)>(kLoadFn))(a_arg); };
			if (!g_loaded) {
				void* const ref = static_cast<char*>(a_self) - 0x20;
				void* const player = *reinterpret_cast<void**>(kThePlayer);
				if (ref == player || !g_queuedPlayer) {
					const bool result = original();
					g_loaded = true;
					return result;
				}
				std::uint32_t spin = 0;
				while (!g_loaded && ++spin < 10000) Sleep(1);
				if (g_log) g_log("ANIM_FIX waited %u ms for the player's animations", spin);
				g_loaded = true;
			}
			return original();
		}

		bool InstallLimitFix()
		{
			const auto* p = reinterpret_cast<const std::uint8_t*>(kMovsxSite);
			if (p[0] == 0x0F && p[1] == 0xB7) { g_log("ANIM_FIX limit: already movzx at %08X", static_cast<unsigned>(kMovsxSite)); return true; }
			if (p[0] != 0x0F || p[1] != 0xBF) {
				g_log("ANIM_FIX limit=FAIL (bytes at %08X are %02X %02X, expected 0F BF)", static_cast<unsigned>(kMovsxSite), p[0], p[1]);
				return false;
			}
			const std::uint8_t movzx = 0xB7;
			return Write(kMovsxSite + 1, &movzx, 1);
		}

		bool InstallLoadingFix()
		{
			const auto old = *reinterpret_cast<const std::uintptr_t*>(kQueueTaskSlot);
			if (!InImage(old)) {
				g_log("ANIM_FIX loading=FAIL (QueuedPlayer vtable slot %08X holds %08X, outside TESV.exe)", static_cast<unsigned>(kQueueTaskSlot), static_cast<unsigned>(old));
				return false;
			}
			// 先に call を書き換える(飛び先が想定どおりでなければ、何も書かずに止める)。
			if (!hook::WriteCall(kLoadCallSite, kLoadFn, reinterpret_cast<std::uintptr_t>(&Load_Hook), "ANIM_FIX_LOAD_HOOK", g_log)) return false;
			g_origQueueTask = old;
			const auto hookFn = reinterpret_cast<std::uintptr_t>(&QueueTask_Hook);
			if (!Write(kQueueTaskSlot, &hookFn, sizeof(hookFn))) { g_log("ANIM_FIX loading=FAIL (vtable write)"); return false; }
			return true;
		}
	}

	void Install(void (*a_log)(const char*, ...))
	{
		g_log = a_log;
		wchar_t         docs[MAX_PATH]{};
		std::error_code ec;
		const bool offFile = SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs)) &&
			std::filesystem::exists(std::filesystem::path(docs) / L"My Games" / L"Skyrim" / L"Skyshim" / L"noanimfix.txt", ec);
		const bool offEnv = GetEnvironmentVariableW(L"SKYSHIM_NO_ANIM_FIX", nullptr, 0) != 0;
		if (offFile || offEnv) {
			a_log("ANIM_FIX=off (noanimfix.txt=%d SKYSHIM_NO_ANIM_FIX=%d)", offFile ? 1 : 0, offEnv ? 1 : 0);
			return;
		}
		const bool limit = InstallLimitFix();
		const bool loading = InstallLoadingFix();
		a_log("ANIM_FIX=%s (built-in Animation Loading Fix 1.1.0; limit=%d loading=%d)", (limit && loading) ? "PASS" : "FAIL", limit ? 1 : 0, loading ? 1 : 0);
		if (limit && loading) plugins::SetSkipped(L"AnimationLoadingFix.dll", "built-in Animation Loading Fix is active");
	}
}
