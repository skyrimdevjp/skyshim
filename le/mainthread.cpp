// メインスレッドでの処理の受け付け(Skyrim LE)。
// ゲームは毎フレーム、メインスレッドで UIManager::ProcessEventQueue(0x00A5C270)を呼ぶ(0x00A5D370 + 0x808 の call)。SKSE 1.7.3 はここに
// 割り込んで UI の処理(Papyrus の UI.Invoke* など)を実行する(Hooks_UI.cpp)。ここも同じにする。
#include "mainthread.h"
#include "game/types.h"
#include "hook.h"

#include <mutex>
#include <vector>

namespace skyshim::le::mainthread
{
	using namespace skyshim::le::game;

	namespace
	{
		std::mutex                          g_mutex;
		std::vector<std::function<void()>> g_tasks;

		constexpr std::uintptr_t kHookSite = 0x00A5D370 + 0x0808;  // call UIManager::ProcessEventQueue
		constexpr std::uintptr_t kOriginal = 0x00A5C270;

		// 元の関数は __thiscall(ecx = UIManager*)。__fastcall で受けると、ecx が第 1 引数、edx が第 2 引数になる。
		void __fastcall Hook(void* a_self, void*)
		{
			(reinterpret_cast<Dummy*>(a_self)->*MemberFn<void (Dummy::*)()>(kOriginal))();
			std::vector<std::function<void()>> tasks;
			{
				std::lock_guard l(g_mutex);
				tasks.swap(g_tasks);
			}
			for (auto& t : tasks) t();
		}
	}

	bool Install(void (*a_log)(const char*, ...))
	{
		return hook::WriteCall(kHookSite, kOriginal, reinterpret_cast<std::uintptr_t>(&Hook), "MAIN_THREAD_HOOK", a_log);
	}

	void Post(std::function<void()> a_task)
	{
		std::lock_guard l(g_mutex);
		g_tasks.push_back(std::move(a_task));
	}
}
