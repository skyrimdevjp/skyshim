// メインスレッドでの処理の受け付け(Skyrim LE)。
// ゲームは毎フレーム、メインスレッドで UIManager::ProcessEventQueue(0x00A5C270)を呼ぶ(0x00A5D370 + 0x808 の call)。SKSE 1.7.3 はここに
// 割り込んで UI の処理(Papyrus の UI.Invoke* など)を実行する(Hooks_UI.cpp)。ここも同じにする。
// ゲームの状態を触る処理(TaskInterface::AddTask など)は、SKSE 1.7.3 と同じく BSTaskPool の処理(0x006A0B30)の呼び出しに割り込んで実行する
// (Hooks_Threads.cpp。Main::Update(0x0069CBD0)+ 0x578 と、0x006910F0 + 0x16 の 2 か所)。UI の処理の場所は Main::Update の外で、
// ゲームのスレッドの印(TLS +0x348、0x006F3590 が調べる)が立っていない。そこで役者や行動グラフを触ると、SexLab が
// 「Task is not on valid thread」を出し、行動グラフの処理(0x00CD7C2A)で落ちた(2026-10-16)。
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
		std::vector<std::function<void()>> g_gameTasks;
		std::vector<void (*)()>            g_frameCallbacks;  // Install の前に登録が終わる

		constexpr std::uintptr_t kHookSite = 0x00A5D370 + 0x0808;  // call UIManager::ProcessEventQueue
		constexpr std::uintptr_t kOriginal = 0x00A5C270;

		constexpr std::uintptr_t kTaskPoolSite1 = 0x0069CBD0 + 0x578;  // Main::Update の中の call BSTaskPool の処理
		constexpr std::uintptr_t kTaskPoolSite2 = 0x006910F0 + 0x016;
		constexpr std::uintptr_t kTaskPoolOriginal = 0x006A0B30;

		void RunAll(std::vector<std::function<void()>>& a_queue)
		{
			std::vector<std::function<void()>> tasks;
			{
				std::lock_guard l(g_mutex);
				tasks.swap(a_queue);
			}
			for (auto& t : tasks) t();
		}

		// 元の関数は __thiscall(ecx = UIManager*)。__fastcall で受けると、ecx が第 1 引数、edx が第 2 引数になる。
		void __fastcall Hook(void* a_self, void*)
		{
			(reinterpret_cast<Dummy*>(a_self)->*MemberFn<void (Dummy::*)()>(kOriginal))();
			RunAll(g_tasks);
			for (const auto fn : g_frameCallbacks) fn();
		}

		// 元の関数は __thiscall(ecx = BSTaskPool*)。
		void __fastcall TaskPoolHook(void* a_self, void*)
		{
			(reinterpret_cast<Dummy*>(a_self)->*MemberFn<void (Dummy::*)()>(kTaskPoolOriginal))();
			RunAll(g_gameTasks);
		}
	}

	void AddFrameCallback(void (*a_fn)())
	{
		if (a_fn) g_frameCallbacks.push_back(a_fn);
	}

	bool Install(void (*a_log)(const char*, ...))
	{
		const bool ui = hook::WriteCall(kHookSite, kOriginal, reinterpret_cast<std::uintptr_t>(&Hook), "MAIN_THREAD_HOOK", a_log);
		const bool game1 = hook::WriteCall(kTaskPoolSite1, kTaskPoolOriginal, reinterpret_cast<std::uintptr_t>(&TaskPoolHook), "GAME_TASK_HOOK", a_log);
		const bool game2 = hook::WriteCall(kTaskPoolSite2, kTaskPoolOriginal, reinterpret_cast<std::uintptr_t>(&TaskPoolHook), "GAME_TASK_HOOK2", a_log);
		return ui && game1 && game2;
	}

	void Post(std::function<void()> a_task)
	{
		std::lock_guard l(g_mutex);
		g_tasks.push_back(std::move(a_task));
	}

	void PostGame(std::function<void()> a_task)
	{
		std::lock_guard l(g_mutex);
		g_gameTasks.push_back(std::move(a_task));
	}
}
