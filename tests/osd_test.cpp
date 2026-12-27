// src/displaytweaks/osd の確認。ソフトウェアの描画(WARP)で実際に描き、文字が出る位置と、描画の状態が元に戻ることを調べる。戻り値 0 が合格。
// 引数: フォント(third_party\SSEDisplayTweaks-MIT\SSETweaks\droidsans.font)。
#include "displaytweaks/osd.h"

#include <wrl/client.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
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
			CD3D11_TEXTURE2D_DESC desc(DXGI_FORMAT_R8G8B8A8_UNORM, w, h, 1, 1, D3D11_BIND_RENDER_TARGET);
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

	Target big(d.Get(), 800, 600), little(d.Get(), 400, 300), other(d.Get(), 64, 64);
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

	// 描画の状態が、全部元に戻る。
	{
		OsdSettings s;
		s.interval = 0.01f;
		Osd o;
		CHECK(o.Create(d.Get(), c.Get(), s, font.data(), font.size(), 1.0f, 1.0f, &Log));
		double time = 0.0;
		for (int i = 0; i < 4; ++i) run(o, big, time);
		ComPtr<ID3D11Buffer>          buffer;
		ComPtr<ID3D11BlendState>      blend;
		ComPtr<ID3D11RasterizerState> raster;
		CD3D11_BUFFER_DESC            bd(256, D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER);
		d->CreateBuffer(&bd, nullptr, &buffer);
		CD3D11_BLEND_DESC blendDesc{ CD3D11_DEFAULT{} };
		blendDesc.IndependentBlendEnable = TRUE;
		d->CreateBlendState(&blendDesc, &blend);
		CD3D11_RASTERIZER_DESC rasterDesc{ CD3D11_DEFAULT{} };
		rasterDesc.ScissorEnable = TRUE;
		d->CreateRasterizerState(&rasterDesc, &raster);
		const float          factor[4]{ 0.1f, 0.2f, 0.3f, 0.4f };
		const UINT           stride = 20, offset = 4;
		const D3D11_VIEWPORT ports[2]{ { 1, 2, 30, 40, 0, 1 }, { 5, 6, 7, 8, 0, 1 } };
		ID3D11RenderTargetView* const views[2]{ other.view.Get(), little.view.Get() };
		c->OMSetRenderTargets(1, views, nullptr);
		c->OMSetBlendState(blend.Get(), factor, 0x1234);
		c->RSSetState(raster.Get());
		c->RSSetViewports(2, ports);
		c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
		c->IASetVertexBuffers(0, 1, buffer.GetAddressOf(), &stride, &offset);
		c->IASetIndexBuffer(buffer.Get(), DXGI_FORMAT_R16_UINT, 2);
		buffer->AddRef();
		const auto references = buffer->Release();
		big.Clear(c.Get());
		o.Draw(big.view.Get());
		CHECK(big.Drawn(c.Get()).count > 100);
		ComPtr<ID3D11RenderTargetView> view;
		ComPtr<ID3D11BlendState>       blend2;
		ComPtr<ID3D11RasterizerState>  raster2;
		ComPtr<ID3D11Buffer>           vertices, indices;
		ComPtr<ID3D11VertexShader>     vs;
		ComPtr<ID3D11ShaderResourceView> texture;
		float                          factor2[4];
		UINT                           mask, stride2, offset2, indexOffset, count = 16;
		D3D11_VIEWPORT                 ports2[16];
		DXGI_FORMAT                    format;
		D3D11_PRIMITIVE_TOPOLOGY       topology;
		c->OMGetRenderTargets(1, &view, nullptr);
		c->OMGetBlendState(&blend2, factor2, &mask);
		c->RSGetState(&raster2);
		c->RSGetViewports(&count, ports2);
		c->IAGetPrimitiveTopology(&topology);
		c->IAGetVertexBuffers(0, 1, &vertices, &stride2, &offset2);
		c->IAGetIndexBuffer(&indices, &format, &indexOffset);
		c->VSGetShader(&vs, nullptr, nullptr);
		c->PSGetShaderResources(0, 1, &texture);
		CHECK(view == other.view && blend2 == blend && factor2[3] == 0.4f && mask == 0x1234 && raster2 == raster);
		CHECK(count == 2 && ports2[0].Width == 30 && ports2[1].TopLeftY == 6 && topology == D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
		CHECK(vertices == buffer && stride2 == 20 && offset2 == 4 && indices == buffer && format == DXGI_FORMAT_R16_UINT && indexOffset == 2 && !vs && !texture);
		vertices.Reset();
		indices.Reset();
		buffer->AddRef();
		CHECK(buffer->Release() == references);  // 参照を残さない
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
