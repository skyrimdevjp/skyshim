#include "frame_limiter.h"

#include <Windows.h>

#include <algorithm>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace skyshim::displaytweaks
{
	namespace
	{
		std::int64_t Now()
		{
			LARGE_INTEGER t;
			QueryPerformanceCounter(&t);
			return t.QuadPart;
		}
	}

	bool FrameLimiter::Init()
	{
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		_frequency = f.QuadPart;
		_margin = _frequency / 1000;  // 1 ms から始めて、実績に合わせる
		_timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE);
		return _timer != nullptr;
	}

	void FrameLimiter::Wait(std::int64_t a_limitUs)
	{
		// 極端に低い制限でも、画面が 1 秒より長く止まらないようにする。
		const auto limit = std::clamp<std::int64_t>(a_limitUs, 0, 1000000) * _frequency / 1000000;
		const auto now = Now();
		const auto target = _deadline + limit;
		if (now >= target) { _deadline = now; return; }
		WaitUntil(target);
		_deadline = target;
	}

	void FrameLimiter::WaitUntil(std::int64_t a_target)
	{
		const auto us = _frequency / 1000000 > 0 ? _frequency / 1000000 : 1;
		auto       left = a_target - Now();
		if (_timer && left > _margin + 200 * us) {
			const auto    sleep = left - _margin;
			LARGE_INTEGER due;
			due.QuadPart = -(sleep * 10000000 / _frequency);
			if (due.QuadPart < 0 && SetWaitableTimer(_timer, &due, 0, nullptr, nullptr, FALSE)) {
				const auto wake = a_target - _margin;
				WaitForSingleObject(_timer, static_cast<DWORD>(sleep * 1000 / _frequency) + 20);
				// 遅れが大きければ、すぐに広げる。小さければ、少しずつ縮める。
				const auto woke = (std::max<std::int64_t>)(Now() - wake, 0);
				_worst = (std::max)(_worst, woke);
				const auto late = woke + 50 * us;
				_margin = late > _margin ? late : _margin - (_margin - late) / 256;
				_margin = std::clamp<std::int64_t>(_margin, 200 * us, 2000 * us);
			}
		}
		while ((left = a_target - Now()) > 0) {
			if (_timer) YieldProcessor();
			else Sleep(0);
		}
	}
}
