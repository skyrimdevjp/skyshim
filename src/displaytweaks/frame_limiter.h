#pragma once
// フレーム制限の待ち。SSE Display Tweaks 0.5.12(SlavicPotato、MIT)の Render/FramerateLimiter.h の役目を引き継ぐ。
// 変更(待ち方は自作):
//   - 元は、待つ間ずっと Sleep(0) を回す(CPU のコアを 1 つ使い切る)。こちらは高精度タイマーで眠り、最後の短い間だけ回す。
//     回す長さは固定にせず、タイマーが遅れて起きた実績から決める。高精度タイマーが無い Windows では、元と同じく Sleep(0) を回す。
//   - 元は「前に待ち終えた時刻」から次の間隔を数えるので、遅れがたまる。こちらは「予定の時刻」から数える。
//     間に合わなかったフレームの後は、取り戻そうとせず、その時刻から数え直す。
#include <cstdint>

namespace skyshim::displaytweaks
{
	class FrameLimiter
	{
	public:
		FrameLimiter() = default;
		FrameLimiter(const FrameLimiter&) = delete;
		FrameLimiter& operator=(const FrameLimiter&) = delete;

		// タイマーを作る。戻り値は、高精度タイマーを使えるか(false でも Wait は使える)。タイマーは、プロセスの終わりまで残す。
		bool Init();
		// 前の予定から a_limitUs マイクロ秒たつまで待つ。同じスレッドから呼ぶ。メモリの確保、ロック、ログは使わない。
		void Wait(std::int64_t a_limitUs);

		// 前に呼んでからの、タイマーが頼んだ時刻より遅れて起きた最大の時間(マイクロ秒)。試験用。
		std::int64_t TakeWorstWake() { const auto v = _worst; _worst = 0; return v * 1000000 / _frequency; }

	private:
		void WaitUntil(std::int64_t a_target);

		void*        _timer{ nullptr };
		std::int64_t _frequency{ 10000000 };
		std::int64_t _deadline{ 0 };
		std::int64_t _worst{ 0 };
		std::int64_t _margin{ 0 };  // タイマーの遅れに備えて、早めに起きる長さ
	};
}
