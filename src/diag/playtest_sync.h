#pragma once
// 自動の試験(playtest.cpp)のうち、試験のスレッドとメインスレッドの受け渡し。ゲームに依存しない(tests/playtest_sync_test.cpp で確かめる)。
// 待つのは試験のスレッドだけで、どの待ちにも上限がある。メインループが止まったら、試験のスレッドは終わり、残りはメインループが再開したときに進む。
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <thread>
#include <type_traits>
#include <utility>

namespace skyshim::diag
{
	template <class T>
	struct Answer
	{
		std::optional<T> value;          // 空なら、間に合わなかったか、例外が出た
		bool             late{ false };  // 間に合わなかった
	};

	// RunOnMain の、2 つのスレッドが共有する領域。
	template <class T>
	struct SharedTask
	{
		enum : int { kWaiting, kRunning, kDone, kCancelled };
		std::atomic<int> state{ kWaiting };
		std::optional<T> value;
	};

	// a_task をメインスレッドで実行し、値(void なら true)を返す。a_limit までに終わらなければ、待つのをやめる。
	// まだ始まっていなければ取り消す。実行中なら、値は共有の領域に入るので、後で終わっても害は無い。
	// だから a_task は、呼ぶ側の変数を参照で持ってはならない。
	template <class Post, class F>
	auto RunOnMain(Post&& a_post, std::chrono::milliseconds a_limit, F a_task)
	{
		using R = std::invoke_result_t<F&>;
		using T = std::conditional_t<std::is_void_v<R>, bool, R>;
		using Shared = SharedTask<T>;
		auto shared = std::make_shared<Shared>();
		a_post([shared, task = std::move(a_task)]() mutable {
			int waiting = Shared::kWaiting;
			if (!shared->state.compare_exchange_strong(waiting, Shared::kRunning)) return;
			try {
				if constexpr (std::is_void_v<R>) { task(); shared->value.emplace(true); }
				else shared->value.emplace(task());
			} catch (...) {
			}
			shared->state = Shared::kDone;
		});
		const auto end = std::chrono::steady_clock::now() + a_limit;
		while (shared->state != Shared::kDone && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(20));
		int waiting = Shared::kWaiting;
		shared->state.compare_exchange_strong(waiting, Shared::kCancelled);
		Answer<T> answer;
		if (shared->state == Shared::kDone) answer.value = std::move(shared->value);
		else answer.late = true;
		return answer;
	}

	// 試験用の入力を押す、離す、終わらせる。終わらせる順:
	//   1. 試験のスレッドが Close を呼ぶ。以後は、新しく押さない。
	//   2. 入力を配る側が、押しているものを離す知らせを配る。
	//   3. その後の、こちらの入力を足さない回で、Finish が true を返す(1 回だけ)。前の回は配り終わっているので、離した知らせは届いている。
	//      ここで、受け取りを外す処理をメインスレッドへ頼む。
	//   4. メインスレッドが、入力を配っていないときに外し、Detached を呼ぶ。
	// メインループが止まっている間は 2 から先が進まず、受け取りは付いたまま残る。再開すると、同じ順で最後まで進む。
	class InputGate
	{
	public:
		enum class Step { kNone, kPress, kHold, kRelease };

		// ---- 試験のスレッド ----
		void Hold(double a_now) { _until = a_now + kLongest; _wanted = true; }
		void Release() { _wanted = false; }
		void Mouse(double a_perSecond, double a_now) { _until = a_now + kLongest; _mouse = a_perSecond; }
		void Close() { _wanted = false; _mouse = 0.0; _closing = true; }
		// 外れたら(初めから付けていなければ、すぐに)true。false なら、メインループが止まっている。
		bool WaitDetached(std::chrono::milliseconds a_limit)
		{
			if (!_attached) return true;
			const auto end = std::chrono::steady_clock::now() + a_limit;
			while (!_detached && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(20));
			if (_detached) return true;
			_late = true;
			return _detached;
		}

		// ---- メインスレッド ----
		// 受け取りを付ける直前に呼ぶ。false なら、もう終わらせているので、付けない。
		bool Attach() { if (_closing) return false; _attached = true; return true; }
		// 受け取りを外した後に呼ぶ。試験のスレッドが、待つのをやめた後なら true。
		bool Detached() { _detached = true; return _late; }

		// ---- 入力を配る側。1 回配るごとに、Next、mouse、Finish の順に呼ぶ ----
		// この回に足す、キーの入力。
		Step Next(double a_now)
		{
			if (a_now > _until) { _wanted = false; _mouse = 0.0; }  // 試験のスレッドが止まっても、押したままにしない
			const bool wanted = _wanted && !_closing;
			const Step step = wanted ? (_down ? Step::kHold : Step::kPress) : (_down ? Step::kRelease : Step::kNone);
			_down = wanted;
			return step;
		}
		[[nodiscard]] double mouse() const { return _mouse; }
		// a_added = この回に、こちらの入力(離す知らせも含む)を足した。true を返したら、外す処理を頼む。
		bool Finish(bool a_added) { return _closing && !a_added && !std::exchange(_asked, true); }

	private:
		static constexpr double kLongest = 10.0;
		std::atomic<bool>       _wanted{ false }, _closing{ false }, _attached{ false }, _detached{ false }, _late{ false };
		std::atomic<double>     _mouse{ 0.0 }, _until{ 0.0 };
		bool                    _down{ false }, _asked{ false };  // 入力を配る側だけが使う
	};
}
