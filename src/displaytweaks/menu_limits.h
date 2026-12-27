#pragma once
// メニューごとのフレーム制限。SSE Display Tweaks 0.5.12(SlavicPotato、MIT)の events.cpp の MenuEventTrack、render.cpp の MenuFramerateLimit と
// HandleMenuEvent を移植したもの。変更: メモリを確保しない固定の配列にした。結果は、表示のスレッドが 1 つのアトミックな値で受け取る(元は、ロックのある待ち行列)。
#include "settings.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>

namespace skyshim::displaytweaks
{
	inline std::int64_t LimitToUs(float a_fps) { return a_fps > 0.0f ? static_cast<std::int64_t>(1000000.0 / a_fps) : 0; }

	class MenuLimits
	{
	public:
		// メニューの制限が働いているときの値。active が false なら、ゲーム中の制限(FramerateLimit)を使う。
		struct Current
		{
			bool         active{ false };
			bool         disableVSync{ false };
			std::int64_t us{ 0 };
		};

		void Configure(const Settings& a_settings) { std::copy(std::begin(a_settings.menu), std::end(a_settings.menu), _limits); }

		// メニューが開いた、または閉じたとき。a_paused は、その後で、一時停止するメニューが開いているか。
		void OnMenu(MenuKind a_kind, bool a_opening, bool a_paused)
		{
			if (!a_paused) {
				_count = 0;
				Publish({});
				return;
			}
			if (a_kind != MenuKind::kOther && a_kind != MenuKind::kAny) {
				auto* const end = _stack + _count;
				auto* const it = std::find(_stack, end, a_kind);
				if (a_opening && it == end && _count < std::size(_stack)) _stack[_count++] = a_kind;
				else if (!a_opening && it != end) { std::copy(it + 1, end, it); --_count; }
			}
			for (std::size_t i = _count; i > 0; --i) {
				if (const auto& m = Limit(_stack[i - 1]); m.fps != 0.0f) { Publish({ true, m.disableVSync, LimitToUs(m.fps) }); return; }
			}
			if (const auto& m = Limit(MenuKind::kAny); m.fps != 0.0f) Publish({ true, m.disableVSync, LimitToUs(m.fps) });
			else Publish({});
		}

		// 表示のスレッドから呼ぶ。
		Current Get() const
		{
			const auto v = _published.load(std::memory_order_acquire);
			return { (v & kActive) != 0, (v & kNoVSync) != 0, static_cast<std::int64_t>(v & kUsMask) };
		}

		const MenuLimit& Limit(MenuKind a_kind) const { return _limits[static_cast<int>(a_kind)]; }

	private:
		static constexpr std::uint64_t kActive = 1ull << 63, kNoVSync = 1ull << 62, kUsMask = kNoVSync - 1;

		void Publish(const Current& a_value)
		{
			_published.store((a_value.active ? kActive : 0) | (a_value.disableVSync ? kNoVSync : 0) | (static_cast<std::uint64_t>(a_value.us) & kUsMask), std::memory_order_release);
		}

		MenuLimit                  _limits[static_cast<int>(MenuKind::kCount)];
		MenuKind                   _stack[static_cast<int>(MenuKind::kCount)]{};
		std::size_t                _count{ 0 };
		std::atomic<std::uint64_t> _published{ 0 };
	};
}
