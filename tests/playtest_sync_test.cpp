// 自動の試験の終わらせ方(src/diag/playtest_sync.h)の試験: 正常な終了、メインループの停止、再開。ゲームは使わない。
#include "diag/playtest_sync.h"

#include <cstdio>
#include <functional>
#include <mutex>
#include <vector>

using namespace skyshim::diag;
using namespace std::chrono_literals;

namespace
{
	int g_failures = 0;
#define CHECK(a_what) \
	do { \
		if (!(a_what)) { printf("  FAIL line %d: %s\n", __LINE__, #a_what); ++g_failures; } \
	} while (false)

	using Clock = std::chrono::steady_clock;
	double Now() { return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }

	template <class F>
	bool Until(F a_condition)
	{
		for (const auto end = Clock::now() + 5s; Clock::now() < end; std::this_thread::sleep_for(1ms))
			if (a_condition()) return true;
		return false;
	}

	// ゲームの代わり: 1 フレームに、入力を配り(playtest.cpp の受け取りと同じ順に InputGate を呼ぶ)、その後で、頼まれた処理を行う。
	struct Game
	{
		InputGate                          gate;
		std::mutex                         taskLock, frame;
		std::vector<std::function<void()>> tasks;
		std::atomic<bool>                  running{ true }, quit{ false }, attached{ false }, keyDown{ false }, dispatching{ false };
		std::atomic<int>                   frames{ 0 }, presses{ 0 }, releases{ 0 }, detaches{ 0 }, lateDetaches{ 0 }, unsafeDetaches{ 0 };
		std::thread                        loop{ [this] {
			for (; !quit; std::this_thread::sleep_for(1ms)) {
				std::lock_guard l(frame);
				if (running) Frame();
			}
		} };

		~Game() { quit = true; loop.join(); }

		void Post(std::function<void()> a_task)
		{
			std::lock_guard l(taskLock);
			tasks.push_back(std::move(a_task));
		}
		auto poster() { return [this](std::function<void()> a_task) { Post(std::move(a_task)); }; }

		void Detach()
		{
			if (dispatching || keyDown) ++unsafeDetaches;
			attached = false;
			++detaches;
			if (gate.Detached()) ++lateDetaches;
		}

		void Frame()
		{
			if (attached) {
				dispatching = true;
				const auto step = gate.Next(Now());
				const bool added = step != InputGate::Step::kNone || gate.mouse() != 0.0;
				if (gate.Finish(added)) Post([this] { Detach(); });
				// 後ろの受け取り(ゲーム)に届く。
				if (step == InputGate::Step::kPress) { keyDown = true; ++presses; }
				if (step == InputGate::Step::kRelease) { keyDown = false; ++releases; }
				dispatching = false;
			}
			std::vector<std::function<void()>> now;
			{
				std::lock_guard l(taskLock);
				now.swap(tasks);
			}
			for (auto& t : now) t();
			++frames;
		}

		void Start()
		{
			CHECK(RunOnMain(poster(), 5s, [this] { if (gate.Attach()) attached = true; }).value.has_value());
			gate.Hold(Now());
			CHECK(Until([this] { return keyDown.load(); }));
		}
		void Pause() { running = false; std::lock_guard l(frame); }  // 途中のフレームが終わるのを待つ

		// 再開した後の、あるべき形: 離す知らせが 1 回届き、その後で 1 回だけ外れ、もう押されない。
		void CheckResumed()
		{
			CHECK(Until([this] { return detaches.load() == 1; }));
			const int seen = frames;
			CHECK(Until([&] { return frames > seen + 5; }));
			CHECK(!keyDown && !attached && presses == 1 && releases == 1);
			CHECK(detaches == 1 && lateDetaches == 1 && unsafeDetaches == 0);
		}
	};

	void Normal()
	{
		printf("normal end\n");
		Game g;
		g.Start();
		const auto answer = RunOnMain(g.poster(), 5s, [] { return 42; });
		CHECK(answer.value == 42 && !answer.late);
		const auto thrown = RunOnMain(g.poster(), 5s, []() -> int { throw 1; });
		CHECK(!thrown.value && !thrown.late);
		g.gate.Close();  // 押したまま終わらせる
		CHECK(g.gate.WaitDetached(5s));
		CHECK(!g.keyDown && !g.attached && g.releases == 1 && g.detaches == 1 && g.lateDetaches == 0 && g.unsafeDetaches == 0);

		InputGate never;  // 受け取りを付ける前にやめたときは、待たない。後から付けることもしない
		never.Close();
		CHECK(never.WaitDetached(0ms) && !never.Attach());
	}

	// 上限で待つのをやめ、押したままの受け取りを外さない。
	void CheckStopped(Game& a_game)
	{
		const auto begin = Clock::now();
		a_game.gate.Close();
		CHECK(!a_game.gate.WaitDetached(200ms));
		CHECK(Clock::now() - begin < 2s);
		CHECK(a_game.attached && a_game.keyDown && a_game.releases == 0 && a_game.detaches == 0);
	}

	void StoppedBetweenFrames()
	{
		printf("main loop stopped, then resumed\n");
		Game g;
		g.Start();
		g.Pause();
		auto       ran = std::make_shared<std::atomic<bool>>(false);
		const auto answer = RunOnMain(g.poster(), 200ms, [ran] { *ran = true; });
		CHECK(!answer.value && answer.late);
		CheckStopped(g);
		g.running = true;
		g.CheckResumed();
		CHECK(!*ran);  // 取り消した処理は、再開しても動かない
	}

	void StoppedInsideTask()
	{
		printf("main loop stopped inside a task, then resumed\n");
		auto go = std::make_shared<std::atomic<bool>>(false);
		Game g;
		g.Start();
		const auto answer = RunOnMain(g.poster(), 200ms, [go] { while (!*go) std::this_thread::sleep_for(1ms); return std::vector<int>(1000, 7); });
		CHECK(!answer.value && answer.late);
		CheckStopped(g);
		*go = true;
		g.CheckResumed();
	}
}

int main()
{
	Normal();
	StoppedBetweenFrames();
	StoppedInsideTask();
	printf(g_failures ? "FAILED (%d)\n" : "PASS\n", g_failures);
	return g_failures ? 1 : 0;
}
