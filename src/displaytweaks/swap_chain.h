#pragma once
// 画面の作成と、作った後に覚えておく状態。作成に成功したときだけ、状態を替える(tests/displaytweaks_test.cpp で確かめる)。自作。
#include <Windows.h>

#include <dxgi.h>

#include <cstring>

namespace skyshim::displaytweaks
{
	// 実際に作れた画面の値。画面の大きさを直すとき(ResizeBuffers、ResizeTarget)と、表示の flags に使う。
	struct Screen
	{
		bool           valid{ false };   // 作れた。false の間は、ゲームの元の引数を使う
		bool           tearing{ false }; // tearing 可で作った
		UINT           width{ 0 }, height{ 0 };  // 0 = ウィンドウの大きさに合わせる
		UINT           flags{ 0 };
		DXGI_MODE_DESC mode{};
	};

	enum class Created { kAsWanted, kFallback, kFailed };

	// a_desc は、ゲームが渡した値。a_wanted で作り、失敗したら、元の値でもう 1 回だけ作る。a_create(desc) は HRESULT を返す。
	//   成功: a_desc は、作った値になる(ゲームは、後でこの値を読む)。a_screen も、その値になる。
	//   両方失敗: a_desc は元の値のまま。a_screen は触らない(前に作れた画面があれば、その値が残る)。
	template <class Create>
	Created CreateScreen(DXGI_SWAP_CHAIN_DESC& a_desc, const DXGI_SWAP_CHAIN_DESC& a_wanted, bool a_fixedSize, Screen& a_screen, HRESULT& a_first, HRESULT& a_result, Create&& a_create)
	{
		const auto before = a_desc;
		auto       outcome = Created::kAsWanted;
		a_desc = a_wanted;
		a_first = a_result = a_create(a_desc);
		if (FAILED(a_result)) {
			const bool changed = std::memcmp(&a_wanted, &before, sizeof(before)) != 0;
			a_desc = before;
			if (changed) a_result = a_create(a_desc);
			if (FAILED(a_result)) { a_desc = before; return Created::kFailed; }
			outcome = Created::kFallback;
		}
		Screen s;
		s.valid = true;
		s.flags = a_desc.Flags;
		s.tearing = (a_desc.Flags & 0x800) != 0;  // DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING
		if (a_fixedSize) { s.width = a_desc.BufferDesc.Width; s.height = a_desc.BufferDesc.Height; }
		s.mode = a_desc.BufferDesc;
		if (!a_desc.Windowed) s.mode.Format = DXGI_FORMAT_UNKNOWN;
		a_screen = s;
		return outcome;
	}
}
