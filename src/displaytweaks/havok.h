#pragma once
// 物理の時間の計算。SSE Display Tweaks 0.5.12(SlavicPotato、MIT)の havok.cpp の計算の部分を移植したもの。
// 変更: 読めない時間(0 以下、NaN)のときは、最も短い時間を使う(元は NaN をそのまま書く)。ゲームに依存しない(tests/displaytweaks_test.cpp)。
#include <algorithm>

namespace skyshim::displaytweaks::havok
{
	inline constexpr float kMinFps = 30.0f;

	struct Range
	{
		float shortest{ 1.0f / 240.0f }, longest{ 1.0f / 60.0f };  // fMaxTime の下限(= 最大 FPS)と上限(= 最小 FPS)。秒
		float complexOffset{ 30.0f };
		bool  performance{ false };
	};

	struct Times { float maxTime, maxTimeComplex; };

	inline float ComplexTime(float a_interval, float a_offset) { return 1.0f / (std::max)(1.0f / a_interval - a_offset, kMinFps); }

	inline Times Calculate(float a_frameTime, const Range& a_range)
	{
		const float interval = a_frameTime > 0.0f ? std::clamp(a_frameTime, a_range.shortest, a_range.longest) : a_range.shortest;
		const float complex = ComplexTime(interval, a_range.complexOffset);
		return { a_range.performance ? complex : interval, complex };
	}

	// 0.5.12 の DRender::GetMaxFramerate。分からないときは 0。a_exclusiveRate は、全画面で VSync のときだけ画面の周波数、ほかは 0。
	inline float KnownMaxFps(float a_exclusiveRate, float a_gameLimit)
	{
		if (a_gameLimit > 0.0f && (a_exclusiveRate <= 0.0f || a_gameLimit < a_exclusiveRate)) return a_gameLimit;
		return a_exclusiveRate;
	}

	// Papyrus の 1 フレームの割り当て(0.5.12 の papyrus.cpp の CalculateUpdateBudget)。短くなるときはすぐ、長くなるときは少しずつ追う。
	class Budget
	{
	public:
		void Configure(float a_baseMs, float a_maxFps) { _perSecond = a_baseMs * 60.0f; _longest = 1.0f / 60.0f; _shortest = 1.0f / a_maxFps; _last = _longest; }
		float Next(float a_frameTime)
		{
			const float t = a_frameTime > 0.0f ? std::clamp(a_frameTime, _shortest, _longest) : _shortest;
			_last = t <= _last ? t : (std::min)(_last + t * 0.0075f, t);
			return _last * _perSecond;
		}

	private:
		float _perSecond{ 72.0f }, _longest{ 1.0f / 60.0f }, _shortest{ 1.0f / 144.0f }, _last{ 1.0f / 60.0f };
	};
}
