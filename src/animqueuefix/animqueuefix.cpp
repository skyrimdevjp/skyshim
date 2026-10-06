// Animation Queue Fix と同じ働き(animqueuefix.h)。自作。
//
// 書き換え先(1.5.97 / 1.7.104 の実行ファイルで確かめた値):
//   関数  BSResource::EntryDB<BShkbHkxDB::DBTraits> の 3 番目の仮想関数  ID 62584 / 63517(RVA 0xAE9A70 / 0xBC7CA0)
//         先頭 48 83 EC 48 48 81 C1 D0 00 00 00、+0x2B が読み込みの要求の call(E8)。ここを差し替える。
//   関数  AnimationFileManagerSingleton の待ち行列を進める関数        ID 63080 / 63995(RVA 0xB0ACD0 / 0xBE94D0)
//   変数  AnimationFileManagerSingleton のポインター                    ID 520994 / 407512(RVA 0x2F51EC0 / 0x325BB90)
//   ロック  シングルトンの +0x14 の BSSpinLock(ゲーム自身も、待ち行列を進める前に同じ場所のロックを取る)
#include "animqueuefix.h"

#include "RE/Skyrim.h"
#include "SKSE/Trampoline.h"

#include <atomic>
#include <cstdint>
#include <cstring>

namespace skyshim::animqueuefix
{
	namespace
	{
		using LoadFn = void (*)(void*, void*);
		using UpdateQueueFn = void (*)(void*);

		constexpr std::size_t kCallOffset = 0x2B;
		constexpr std::size_t kLockOffset = 0x14;
		// 書き換え先の関数の先頭(両方の版で同じ)。別の関数を書き換えないための確認に使う。
		constexpr std::uint8_t kPrologue[] = { 0x48, 0x83, 0xEC, 0x48, 0x48, 0x81, 0xC1, 0xD0, 0x00, 0x00, 0x00 };

		LoadFn            g_original = nullptr;
		UpdateQueueFn     g_updateQueue = nullptr;
		void**            g_manager = nullptr;
		LogFn             g_log = nullptr;
		std::atomic<bool> g_calledOnce{ false };

		// 読み込みを頼んだあとで、待ち行列を進める。
		void LoadAnimation_Hook(void* a_db, void* a_entry)
		{
			g_original(a_db, a_entry);
			if (!g_calledOnce.exchange(true) && g_log) g_log("ANIM_QUEUE_FIX first call");  // 動いたことの記録(1 回だけ)
			void* const manager = *g_manager;
			if (!manager) return;
			auto* const lock = reinterpret_cast<RE::BSSpinLock*>(reinterpret_cast<std::uintptr_t>(manager) + kLockOffset);
			RE::BSSpinLockGuard guard(*lock);
			g_updateQueue(manager);
		}
	}

	bool Install(LogFn a_log)
	{
		const std::uintptr_t func = RELOCATION_ID(62584, 63517).address();
		const std::uintptr_t site = func + kCallOffset;
		if (std::memcmp(reinterpret_cast<const void*>(func), kPrologue, sizeof(kPrologue)) != 0 || *reinterpret_cast<const std::uint8_t*>(site) != 0xE8) {
			a_log("ANIM_QUEUE_FIX=FAIL (unexpected code at %p)", reinterpret_cast<void*>(func));
			return false;
		}
		g_updateQueue = reinterpret_cast<UpdateQueueFn>(RELOCATION_ID(63080, 63995).address());
		g_manager = reinterpret_cast<void**>(RELOCATION_ID(520994, 407512).address());
		g_log = a_log;

		static SKSE::Trampoline trampoline;
		trampoline.create(64);
		g_original = reinterpret_cast<LoadFn>(trampoline.write_call<5>(site, reinterpret_cast<std::uintptr_t>(&LoadAnimation_Hook)));
		a_log("ANIM_QUEUE_FIX=PASS site=%p original=%p updateQueue=%p manager=%p", reinterpret_cast<void*>(site), reinterpret_cast<void*>(g_original),
			reinterpret_cast<void*>(g_updateQueue), reinterpret_cast<void*>(g_manager));
		return true;
	}
}
