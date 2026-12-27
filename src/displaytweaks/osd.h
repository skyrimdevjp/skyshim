#pragma once
// 画面の隅に FPS などを出す。SSE Display Tweaks 0.5.12(SlavicPotato、MIT。同じフォルダの LICENSE)の osd.cpp の移植。
// 主な変更:
//   - 描く先は、呼ぶ側が渡す(元は、その時に付いているものへ描く)。ビューポートも、描く先の大きさにする。画面の大きさが変わっても位置がずれない。
//   - 描画の状態は、使う分を自分で保存して戻す。文字は、固定の大きさの領域に作る(毎フレームの確保はしない)。
//   - 描画に失敗したら、OSD だけを止める。
// ゲームにも CommonLib にも依存しない(tests/osd_test.cpp で、実際に描いて確かめる)。
#include "settings.h"

#include <d3d11.h>

#include <atomic>
#include <cstdint>
#include <memory>

namespace skyshim::displaytweaks
{
	class Osd
	{
	public:
		using LogFn = void (*)(const char*, ...);
		// 1 行の文字を書く。空なら、その行は出さない。
		using LineFn = void (*)(wchar_t* a_text, std::size_t a_size);

		Osd();
		~Osd();

		// a_font は、組み込みのフォント(MakeSpriteFont の形式)。a_stretch は、画面の大きさ ÷ ウィンドウの大きさ(ScaleToWindow が無効なら使わない)。
		bool Create(ID3D11Device* a_device, ID3D11DeviceContext* a_context, const OsdSettings& a_settings, const void* a_font, std::size_t a_fontSize, float a_stretchX, float a_stretchY, LogFn a_log);
		void AddLine(LineFn a_line);  // Create の後、最初の表示の前に呼ぶ

		bool Toggle() { const bool v = !_visible.load(std::memory_order_relaxed); _visible.store(v, std::memory_order_relaxed); return v; }  // 表示とは別のスレッドから呼んでよい(呼ぶスレッドは 1 つ)
		// 表示の直前。
		void Draw(ID3D11RenderTargetView* a_target);
		// 表示の直後。a_seconds は、増え続ける時刻(秒)。
		void EndFrame(double a_seconds);

		[[nodiscard]] const wchar_t* text() const;

	private:
		struct Impl;
		std::unique_ptr<Impl> _impl;
		std::atomic<bool>     _visible{ false };
	};
}
