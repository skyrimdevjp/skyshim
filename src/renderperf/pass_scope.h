#pragma once
// 太陽の影の収集(段階 B)の間だけ有効になる、スレッドごとの情報(docs/RENDER_PERF_SPEC.md の 5.1)。
// 確保、ロック、写しは無い。ゲームにも CommonLib にも依存しない(tests/renderperf_pass_scope_test.cpp)。
#include <cstdint>

namespace skyshim::renderperf
{
	struct PassInfo
	{
		const void*   camera{ nullptr };  // 比べるだけ。中身は読まない
		std::uint32_t cascade{ 0 };
	};

	class PassScope
	{
	public:
		struct Slot
		{
			std::uint64_t frame{ 0 };
			std::uint32_t depth{ 0 };
			bool          active{ false };
			PassInfo      info{};
		};

		PassScope(Slot& a_slot, std::uint64_t a_frame, const PassInfo& a_info) : _slot(a_slot)
		{
			// 前のフレームの後片付けが走らなかったとき(構造化例外など)は、最初からにする。
			if (a_slot.frame != a_frame) {
				a_slot.frame = a_frame;
				a_slot.depth = 0;
				a_slot.active = false;
			}
			_previous = a_slot.active;
			// 最も外側かどうかは、印ではなく深さで決める(印で決めると、3 段目が外側の数値を上書きする)。
			if (a_slot.depth++ == 0) {
				a_slot.info = a_info;
				a_slot.active = true;
			} else {
				a_slot.active = false;
			}
		}

		~PassScope()
		{
			if (_slot.depth) --_slot.depth;
			_slot.active = _previous;
		}

		PassScope(const PassScope&) = delete;
		PassScope& operator=(const PassScope&) = delete;

		// 有効なら情報を、そうでなければ nullptr を返す。
		static const PassInfo* Current(const Slot& a_slot, std::uint64_t a_frame)
		{
			return a_slot.active && a_slot.frame == a_frame ? &a_slot.info : nullptr;
		}

	private:
		Slot& _slot;
		bool  _previous{ false };
	};
}
