// src/displaytweaks/osd の確認。ソフトウェアの描画(WARP)で実際に描き、文字が出る位置と、描画の状態が元に戻ることを調べる。戻り値 0 が合格。
// 引数: フォント(third_party\SSEDisplayTweaks-MIT\SSETweaks\droidsans.font)。
#include "displaytweaks/osd.h"

#include "d3d11_state_snapshot.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <iterator>
#include <vector>

using namespace skyshim::displaytweaks;
using Microsoft::WRL::ComPtr;

namespace
{
	int g_failed = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++g_failed; } } while (0)
	void Log(const char* a_text, ...) { printf("  %s\n", a_text); }

	struct Target
	{
		ComPtr<ID3D11Texture2D>        texture, copy;
		ComPtr<ID3D11RenderTargetView> view;
		UINT                           w, h;
		Target(ID3D11Device* d, UINT a_w, UINT a_h) : w(a_w), h(a_h)
		{
			CD3D11_TEXTURE2D_DESC desc(DXGI_FORMAT_R8G8B8A8_UNORM, w, h, 1, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
			d->CreateTexture2D(&desc, nullptr, &texture);
			d->CreateRenderTargetView(texture.Get(), nullptr, &view);
			desc.BindFlags = 0; desc.Usage = D3D11_USAGE_STAGING; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			d->CreateTexture2D(&desc, nullptr, &copy);
		}
		struct Box { UINT l, t, r, b, count; };
		// 背景(青)と違う画素の範囲。
		Box Drawn(ID3D11DeviceContext* c)
		{
			c->CopyResource(copy.Get(), texture.Get());
			D3D11_MAPPED_SUBRESOURCE m{};
			c->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &m);
			Box b{ w, h, 0, 0, 0 };
			for (UINT y = 0; y < h; ++y) for (UINT x = 0; x < w; ++x) {
				const auto p = reinterpret_cast<const std::uint32_t*>(static_cast<const char*>(m.pData) + y * m.RowPitch)[x];
				if (p != 0xFFFF0000u) { b.l = (std::min)(b.l, x); b.r = (std::max)(b.r, x); b.t = (std::min)(b.t, y); b.b = (std::max)(b.b, y); ++b.count; }
			}
			c->Unmap(copy.Get(), 0);
			return b;
		}
		void Clear(ID3D11DeviceContext* c) { const float blue[]{ 0, 0, 1, 1 }; c->ClearRenderTargetView(view.Get(), blue); }
	};
}

int main(int argc, char** argv)
{
	std::ifstream           file(argc > 1 ? argv[1] : "third_party/SSEDisplayTweaks-MIT/SSETweaks/droidsans.font", std::ios::binary);
	const std::vector<char> font{ std::istreambuf_iterator<char>(file), {} };
	CHECK(!font.empty());
	ComPtr<ID3D11Device>        d;
	ComPtr<ID3D11DeviceContext> c;
	CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, nullptr, &c)));
	if (g_failed) return 1;

	Target big(d.Get(), 800, 600), little(d.Get(), 400, 300);
	const auto run = [&](Osd& o, Target& t, double& time) { t.Clear(c.Get()); o.Draw(t.view.Get()); time += 0.02; o.EndFrame(time); };

	for (int align = 1; align <= 4; ++align) {
		OsdSettings s;
		s.enabled = true;
		s.align = align;
		s.interval = 0.1f;
		s.show = OsdSettings::kFps | OsdSettings::kFrametime | OsdSettings::kCounter;
		Osd o;
		CHECK(o.Create(d.Get(), c.Get(), s, font.data(), font.size(), 1.0f, 1.0f, &Log));
		o.AddLine([](wchar_t* t, std::size_t n) { wcscpy_s(t, n, L"\x3042 extra"); });  // フォントに無い文字でも失敗しない
		o.AddLine([](wchar_t*, std::size_t) {});                                        // 空の行は出さない
		double time = 100.0;
		run(o, big, time);
		CHECK(big.Drawn(c.Get()).count == 0);  // 出し始めは描かない
		for (int i = 0; i < 20; ++i) run(o, big, time);
		CHECK(wcsncmp(o.text(), L"FPS: 50.0\nFrametime: 20.00 ms\nFrames: ", 37) == 0);
		CHECK(wcsstr(o.text(), L"extra") && o.text()[wcslen(o.text()) - 1] == L'a');
		for (auto* const t : { &big, &little, &big }) {  // 画面の大きさが変わっても、隅に付く
			run(o, *t, time);
			const auto b = t->Drawn(c.Get());
			const bool right = align == 2 || align == 4, bottom = align >= 3;
			CHECK(b.count > 200);
			CHECK(right ? b.r > t->w - 40 && b.l > t->w / 3 : b.l < 12 && b.r < t->w * 2 / 3);
			CHECK(bottom ? b.b > t->h - 40 && b.t > t->h / 2 : b.t < 20 && b.b < t->h / 2);
		}
		o.Toggle();
		run(o, big, time);
		CHECK(big.Drawn(c.Get()).count == 0);
		time += 60.0;  // 消している間の時間を、フレームの時間に数えない
		o.Toggle();
		for (int i = 0; i < 4; ++i) run(o, big, time);
		CHECK(big.Drawn(c.Get()).count > 200 && wcsncmp(o.text(), L"FPS: 50.0", 9) == 0);
	}

	// 描画の状態が、全部元に戻る(付いている物も、使われていない所も)。描く先と同じ画像が、テクスチャの 0 番に付いていた場合も。
	{
		OsdSettings s;
		s.interval = 0.01f;
		Osd o;
		CHECK(o.Create(d.Get(), c.Get(), s, font.data(), font.size(), 1.0f, 1.0f, &Log));
		double time = 0.0;
		for (int i = 0; i < 4; ++i) run(o, big, time);
		BoundState                       state(d.Get());
		ComPtr<ID3D11ShaderResourceView> self;
		CHECK(SUCCEEDED(d->CreateShaderResourceView(big.texture.Get(), nullptr, &self)) && state.ready);
		if (g_failed) return 1;
		for (auto* const first : { static_cast<ID3D11ShaderResourceView*>(nullptr), self.Get() }) for (const UINT rects : { 0u, 1u, 16u }) {
			big.Clear(c.Get());
			state.Bind(c.Get(), first, rects);
			state.buffer->AddRef();
			const auto          references = state.buffer->Release();
			const StateSnapshot before(c.Get());
			o.Draw(big.view.Get());
			const StateSnapshot after(c.Get());
			CHECK(before.bound() > 40 && after.Same(before));
			state.buffer->AddRef();
			CHECK(state.buffer->Release() == references);  // 参照を残さない
			CHECK(big.Drawn(c.Get()).count > 100);
		}
		c->ClearState();
		const StateSnapshot before(c.Get());
		o.Draw(big.view.Get());
		CHECK(StateSnapshot(c.Get()).Same(before));
	}
	// 同じ Osd を、作り直した装置に付け替える。
	{
		OsdSettings s;
		s.interval = 0.01f;
		Osd    o;
		double time = 0.0;
		CHECK(o.Create(d.Get(), c.Get(), s, font.data(), font.size(), 1.0f, 1.0f, &Log));
		for (int i = 0; i < 4; ++i) run(o, big, time);
		ComPtr<ID3D11Device>        d2;
		ComPtr<ID3D11DeviceContext> c2;
		CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d2, nullptr, &c2)));
		CHECK(o.Create(d2.Get(), c2.Get(), s, font.data(), font.size(), 1.0f, 1.0f, &Log));
		Target next(d2.Get(), 800, 600);
		for (int i = 0; i < 4; ++i) { next.Clear(c2.Get()); o.Draw(next.view.Get()); time += 0.02; o.EndFrame(time); }
		CHECK(next.Drawn(c2.Get()).count > 200);
	}
	// 壊れたフォントは、OSD だけを止める。
	{
		Osd o;
		CHECK(!o.Create(d.Get(), c.Get(), {}, font.data(), 100, 1.0f, 1.0f, &Log));
		o.Draw(big.view.Get());
		o.EndFrame(1.0);
	}
	printf(g_failed ? "FAILED %d\n" : "PASS\n", g_failed);
	return g_failed ? 1 : 0;
}
