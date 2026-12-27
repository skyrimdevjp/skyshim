#pragma once
// 描画の状態を全部読み取って比べる(osd_test と menuframework_test)。描く前と後で、付いている物、番号、値のどれも変わらないことを確かめる。
// 参照は持つが、比べるのはアドレス。D3D11 の装置の機能レベル 11_0 までの状態を対象にする(ストリーム出力の位置のように、読み取れないものは含まない)。
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

class StateSnapshot
{
public:
	explicit StateSnapshot(ID3D11DeviceContext* c)
	{
		Stage(c, "VS", &ID3D11DeviceContext::VSGetShader, &ID3D11DeviceContext::VSGetConstantBuffers, &ID3D11DeviceContext::VSGetShaderResources, &ID3D11DeviceContext::VSGetSamplers);
		Stage(c, "PS", &ID3D11DeviceContext::PSGetShader, &ID3D11DeviceContext::PSGetConstantBuffers, &ID3D11DeviceContext::PSGetShaderResources, &ID3D11DeviceContext::PSGetSamplers);
		Stage(c, "GS", &ID3D11DeviceContext::GSGetShader, &ID3D11DeviceContext::GSGetConstantBuffers, &ID3D11DeviceContext::GSGetShaderResources, &ID3D11DeviceContext::GSGetSamplers);
		Stage(c, "HS", &ID3D11DeviceContext::HSGetShader, &ID3D11DeviceContext::HSGetConstantBuffers, &ID3D11DeviceContext::HSGetShaderResources, &ID3D11DeviceContext::HSGetSamplers);
		Stage(c, "DS", &ID3D11DeviceContext::DSGetShader, &ID3D11DeviceContext::DSGetConstantBuffers, &ID3D11DeviceContext::DSGetShaderResources, &ID3D11DeviceContext::DSGetSamplers);
		Stage(c, "CS", &ID3D11DeviceContext::CSGetShader, &ID3D11DeviceContext::CSGetConstantBuffers, &ID3D11DeviceContext::CSGetShaderResources, &ID3D11DeviceContext::CSGetSamplers);
		{
			ID3D11UnorderedAccessView* views[D3D11_PS_CS_UAV_REGISTER_COUNT]{};
			c->CSGetUnorderedAccessViews(0, D3D11_PS_CS_UAV_REGISTER_COUNT, views);
			Objects("CS UAV", views);
		}
		{
			constexpr UINT kSlots = D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT;
			ID3D11Buffer * buffers[kSlots]{}, *index = nullptr;
			UINT           strides[kSlots]{}, offsets[kSlots]{}, offset = 0;
			DXGI_FORMAT    format{};
			c->IAGetVertexBuffers(0, kSlots, buffers, strides, offsets);
			Objects("vertex buffer", buffers);
			Value("vertex buffer strides", strides);
			Value("vertex buffer offsets", offsets);
			c->IAGetIndexBuffer(&index, &format, &offset);
			Object("index buffer", index);
			Value("index buffer format", format);
			Value("index buffer offset", offset);
			ID3D11InputLayout*       layout = nullptr;
			D3D11_PRIMITIVE_TOPOLOGY topology{};
			c->IAGetInputLayout(&layout);
			c->IAGetPrimitiveTopology(&topology);
			Object("input layout", layout);
			Value("topology", topology);
		}
		{
			constexpr UINT        kRects = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
			ID3D11RasterizerState* raster = nullptr;
			D3D11_VIEWPORT        ports[kRects]{};
			D3D11_RECT            rects[kRects]{};
			UINT                  portCount = kRects, rectCount = kRects;
			c->RSGetState(&raster);
			c->RSGetViewports(&portCount, ports);
			c->RSGetScissorRects(&rectCount, rects);
			Object("rasterizer", raster);
			Value("viewport count", portCount);
			Value("viewports", ports);
			Value("scissor count", rectCount);
			Value("scissor rects", rects);
		}
		{
			ID3D11RenderTargetView*    targets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
			ID3D11UnorderedAccessView* views[D3D11_PS_CS_UAV_REGISTER_COUNT]{};
			ID3D11DepthStencilView*    depth = nullptr;
			ID3D11BlendState*          blend = nullptr;
			ID3D11DepthStencilState*   depthState = nullptr;
			float                      factor[4]{};
			UINT                       mask = 0, stencil = 0;
			c->OMGetRenderTargetsAndUnorderedAccessViews(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, targets, &depth, 0, D3D11_PS_CS_UAV_REGISTER_COUNT, views);
			c->OMGetBlendState(&blend, factor, &mask);
			c->OMGetDepthStencilState(&depthState, &stencil);
			Objects("render target", targets);
			Objects("OM UAV", views);
			Object("depth view", depth);
			Object("blend", blend);
			Value("blend factor", factor);
			Value("sample mask", mask);
			Object("depth state", depthState);
			Value("stencil", stencil);
		}
		{
			ID3D11Buffer*    streams[D3D11_SO_BUFFER_SLOT_COUNT]{};
			ID3D11Predicate* predicate = nullptr;
			BOOL             value = FALSE;
			c->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT, streams);
			c->GetPredication(&predicate, &value);
			Objects("stream output", streams);
			Object("predicate", predicate);
			Value("predicate value", value);
		}
	}

	// 違うものの名前を出す。同じなら true。
	bool Same(const StateSnapshot& a_other) const
	{
		bool same = _items.size() == a_other._items.size();
		for (std::size_t i = 0; i < _items.size() && i < a_other._items.size(); ++i)
			if (_items[i].bytes != a_other._items[i].bytes) { printf("  state changed: %s\n", _items[i].name.c_str()); same = false; }
		return same;
	}
	// 付いている物の数(試験の準備が、本当に状態を付けたかを見る)。
	std::size_t bound() const { return _bound; }

private:
	struct Item { std::string name; std::vector<std::uint8_t> bytes; };

	template <class T>
	void Value(const char* a_name, const T& a_value)
	{
		const auto* const p = reinterpret_cast<const std::uint8_t*>(&a_value);
		_items.push_back({ a_name, { p, p + sizeof(T) } });
	}
	void Object(const std::string& a_name, IUnknown* a_object)
	{
		Value(a_name.c_str(), a_object);
		if (a_object) { ++_bound; a_object->Release(); }  // 付いている間は、コンテキストが参照を持つ
	}
	template <class T, std::size_t N>
	void Objects(const char* a_name, T* (&a_list)[N])
	{
		for (std::size_t i = 0; i < N; ++i) Object(std::string(a_name) + " " + std::to_string(i), a_list[i]);
	}
	template <class S, class C, class R, class P>
	void Stage(ID3D11DeviceContext* c, const char* a_name, void (__stdcall ID3D11DeviceContext::*a_shader)(S**, ID3D11ClassInstance**, UINT*), C a_constants, R a_resources, P a_samplers)
	{
		S*                        shader = nullptr;
		ID3D11Buffer*             constants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT]{};
		ID3D11ShaderResourceView* resources[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
		ID3D11SamplerState*       samplers[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT]{};
		(c->*a_shader)(&shader, nullptr, nullptr);
		(c->*a_constants)(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, constants);
		(c->*a_resources)(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, resources);
		(c->*a_samplers)(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, samplers);
		const std::string name = a_name;
		Object(name + " shader", shader);
		Objects((name + " constants").c_str(), constants);
		Objects((name + " resource").c_str(), resources);
		Objects((name + " sampler").c_str(), samplers);
	}

	std::vector<Item> _items;
	std::size_t       _bound{ 0 };
};

// 替えられ得る状態に、見分けの付く物を付ける。使われていない状態だけでなく、付いている物も戻ることを確かめるため。
class BoundState
{
public:
	template <class T> using Com = Microsoft::WRL::ComPtr<T>;

	explicit BoundState(ID3D11Device* d)
	{
		const auto compile = [](const char* a_code, const char* a_profile) {
			Com<ID3DBlob> code;
			D3DCompile(a_code, strlen(a_code), nullptr, nullptr, nullptr, "main", a_profile, 0, 0, &code, nullptr);
			return code;
		};
		const auto vsCode = compile("float4 main(float4 p : POSITION) : SV_Position { return p; }", "vs_5_0"), psCode = compile("float4 main() : SV_Target { return 1; }", "ps_5_0");
		const auto gsCode = compile("struct V { float4 p : SV_Position; }; [maxvertexcount(1)] void main(point V v[1], inout PointStream<V> s) { s.Append(v[0]); }", "gs_5_0");
		const auto hsCode = compile("struct V { float4 p : SV_Position; }; struct C { float e[4] : SV_TessFactor; float i[2] : SV_InsideTessFactor; }; C k() { C c; c.e[0] = c.e[1] = c.e[2] = c.e[3] = c.i[0] = c.i[1] = 1; return c; }"
			"[domain(\"quad\")] [partitioning(\"integer\")] [outputtopology(\"point\")] [outputcontrolpoints(1)] [patchconstantfunc(\"k\")] V main(InputPatch<V, 1> p, uint i : SV_OutputControlPointID) { return p[i]; }", "hs_5_0");
		const auto dsCode = compile("struct V { float4 p : SV_Position; }; struct C { float e[4] : SV_TessFactor; float i[2] : SV_InsideTessFactor; }; [domain(\"quad\")] V main(C c, float2 u : SV_DomainLocation, OutputPatch<V, 1> p) { return p[0]; }", "ds_5_0");
		const auto csCode = compile("RWTexture2D<uint> t; [numthreads(1, 1, 1)] void main() { t[uint2(0, 0)] = 1; }", "cs_5_0");
		if (!vsCode || !psCode || !gsCode || !hsCode || !dsCode || !csCode) return;
		d->CreateVertexShader(vsCode->GetBufferPointer(), vsCode->GetBufferSize(), nullptr, &vs);
		d->CreatePixelShader(psCode->GetBufferPointer(), psCode->GetBufferSize(), nullptr, &ps);
		d->CreateGeometryShader(gsCode->GetBufferPointer(), gsCode->GetBufferSize(), nullptr, &gs);
		d->CreateHullShader(hsCode->GetBufferPointer(), hsCode->GetBufferSize(), nullptr, &hs);
		d->CreateDomainShader(dsCode->GetBufferPointer(), dsCode->GetBufferSize(), nullptr, &ds);
		d->CreateComputeShader(csCode->GetBufferPointer(), csCode->GetBufferSize(), nullptr, &cs);
		const D3D11_INPUT_ELEMENT_DESC element{ "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 };
		d->CreateInputLayout(&element, 1, vsCode->GetBufferPointer(), vsCode->GetBufferSize(), &layout);
		CD3D11_BUFFER_DESC bufferDesc(256, D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER), constantsDesc(64, D3D11_BIND_CONSTANT_BUFFER), streamDesc(256, D3D11_BIND_STREAM_OUTPUT);
		d->CreateBuffer(&bufferDesc, nullptr, &buffer);
		d->CreateBuffer(&constantsDesc, nullptr, &constants);
		d->CreateBuffer(&streamDesc, nullptr, &stream);
		CD3D11_BLEND_DESC blendDesc{ CD3D11_DEFAULT{} };
		blendDesc.IndependentBlendEnable = TRUE;
		d->CreateBlendState(&blendDesc, &blend);
		CD3D11_RASTERIZER_DESC rasterDesc{ CD3D11_DEFAULT{} };
		rasterDesc.ScissorEnable = TRUE;
		d->CreateRasterizerState(&rasterDesc, &raster);
		CD3D11_DEPTH_STENCIL_DESC depthDesc{ CD3D11_DEFAULT{} };
		depthDesc.StencilEnable = TRUE;
		d->CreateDepthStencilState(&depthDesc, &depthState);
		CD3D11_SAMPLER_DESC samplerDesc{ CD3D11_DEFAULT{} };
		samplerDesc.MaxAnisotropy = 7;
		d->CreateSamplerState(&samplerDesc, &sampler);
		const auto texture = [&](DXGI_FORMAT a_format, UINT a_bind) {
			Com<ID3D11Texture2D>  t;
			CD3D11_TEXTURE2D_DESC desc(a_format, 64, 64, 1, 1, a_bind);
			d->CreateTexture2D(&desc, nullptr, &t);
			return t;
		};
		if (const auto t = texture(DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE)) d->CreateShaderResourceView(t.Get(), nullptr, &image);
		for (auto& view : targets) if (const auto t = texture(DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET)) d->CreateRenderTargetView(t.Get(), nullptr, &view);
		for (auto& view : storage) if (const auto t = texture(DXGI_FORMAT_R32_UINT, D3D11_BIND_UNORDERED_ACCESS)) d->CreateUnorderedAccessView(t.Get(), nullptr, &view);
		if (const auto t = texture(DXGI_FORMAT_D24_UNORM_S8_UINT, D3D11_BIND_DEPTH_STENCIL)) d->CreateDepthStencilView(t.Get(), nullptr, &depth);
		ready = vs && ps && gs && hs && ds && cs && layout && buffer && constants && stream && blend && raster && depthState && sampler && image && targets[0] && targets[1] && storage[0] && storage[1] && depth;
	}

	// a_first: テクスチャの 0 番に付ける物(nullptr なら、ほかと同じ画像)。a_rects: シザー矩形の数。
	void Bind(ID3D11DeviceContext* c, ID3D11ShaderResourceView* a_first, UINT a_rects)
	{
		c->ClearState();
		c->VSSetShader(vs.Get(), nullptr, 0); c->PSSetShader(ps.Get(), nullptr, 0); c->GSSetShader(gs.Get(), nullptr, 0);
		c->HSSetShader(hs.Get(), nullptr, 0); c->DSSetShader(ds.Get(), nullptr, 0); c->CSSetShader(cs.Get(), nullptr, 0);
		for (const UINT slot : { 0u, 1u, 13u }) {
			c->VSSetConstantBuffers(slot, 1, constants.GetAddressOf()); c->PSSetConstantBuffers(slot, 1, constants.GetAddressOf()); c->GSSetConstantBuffers(slot, 1, constants.GetAddressOf());
			c->HSSetConstantBuffers(slot, 1, constants.GetAddressOf()); c->DSSetConstantBuffers(slot, 1, constants.GetAddressOf()); c->CSSetConstantBuffers(slot, 1, constants.GetAddressOf());
			c->VSSetSamplers(slot, 1, sampler.GetAddressOf()); c->PSSetSamplers(slot, 1, sampler.GetAddressOf()); c->CSSetSamplers(slot, 1, sampler.GetAddressOf());
			c->VSSetShaderResources(slot, 1, image.GetAddressOf()); c->PSSetShaderResources(slot, 1, image.GetAddressOf()); c->CSSetShaderResources(slot, 1, image.GetAddressOf());
		}
		if (a_first) c->PSSetShaderResources(0, 1, &a_first);
		const UINT stride = 20, offset = 4;
		for (const UINT slot : { 0u, 1u }) c->IASetVertexBuffers(slot, 1, buffer.GetAddressOf(), &stride, &offset);
		c->IASetIndexBuffer(buffer.Get(), DXGI_FORMAT_R16_UINT, 2);
		c->IASetInputLayout(layout.Get());
		c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
		c->SOSetTargets(1, stream.GetAddressOf(), &offset);
		const D3D11_VIEWPORT ports[2]{ { 1, 2, 30, 40, 0, 1 }, { 5, 6, 7, 8, 0, 1 } };
		D3D11_RECT           rects[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
		for (LONG i = 0; i < static_cast<LONG>(std::size(rects)); ++i) rects[i] = { i, i + 1, i + 10, i + 20 };
		c->RSSetViewports(2, ports);
		c->RSSetScissorRects(a_rects, rects);
		c->RSSetState(raster.Get());
		const float                      factor[4]{ 0.1f, 0.2f, 0.3f, 0.4f };
		ID3D11RenderTargetView* const    views[2]{ targets[0].Get(), targets[1].Get() };
		ID3D11UnorderedAccessView* const stores[1]{ storage[0].Get() };
		c->OMSetBlendState(blend.Get(), factor, 0x1234);
		c->OMSetDepthStencilState(depthState.Get(), 9);
		c->OMSetRenderTargetsAndUnorderedAccessViews(2, views, depth.Get(), 2, 1, stores, nullptr);
		c->CSSetUnorderedAccessViews(1, 1, storage[1].GetAddressOf(), nullptr);
	}

	bool                           ready{ false };
	Com<ID3D11VertexShader>        vs;
	Com<ID3D11PixelShader>         ps;
	Com<ID3D11GeometryShader>      gs;
	Com<ID3D11HullShader>          hs;
	Com<ID3D11DomainShader>        ds;
	Com<ID3D11ComputeShader>       cs;
	Com<ID3D11InputLayout>         layout;
	Com<ID3D11Buffer>              buffer, constants, stream;
	Com<ID3D11BlendState>          blend;
	Com<ID3D11RasterizerState>     raster;
	Com<ID3D11DepthStencilState>   depthState;
	Com<ID3D11SamplerState>        sampler;
	Com<ID3D11ShaderResourceView>  image;
	Com<ID3D11RenderTargetView>    targets[2];
	Com<ID3D11UnorderedAccessView> storage[2];
	Com<ID3D11DepthStencilView>    depth;
};
