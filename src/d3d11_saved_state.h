#pragma once
// 画面に重ねて描く間、D3D11 の描画の状態を保存して戻す。OSD(src/displaytweaks/osd.cpp)と、メニュー(src/menuframework/host.cpp)が使う。自作。
#include <d3d11.h>

#include <algorithm>
#include <iterator>

namespace skyshim
{
	// SpriteBatch(DirectXTK oct2025 の PrepareForRendering と RenderBatch)、ImGui の DX11 の描画、こちらが替える状態だけを保存する。ゲームは自分の設定した状態を
	// 覚えていて、同じ値は設定し直さないので、必ず戻す。UAV は、OMSetRenderTargets を呼ぶと外れるので、付いていれば戻す。
	// 保存しないもの: シザー矩形(SpriteBatch は使わない。ImGui は自分で戻す)、2 番目以降の頂点バッファ・定数・テクスチャ・サンプラー。
	class SavedState
	{
	public:
		explicit SavedState(ID3D11DeviceContext* a_context) : c(a_context)
		{
			c->OMGetRenderTargetsAndUnorderedAccessViews(kTargets, targets, &depth, 0, kViews, views);
			c->OMGetBlendState(&blend, factor, &mask);
			c->OMGetDepthStencilState(&depthState, &stencil);
			c->RSGetState(&raster);
			viewportCount = kViewports;
			c->RSGetViewports(&viewportCount, viewports);
			c->IAGetPrimitiveTopology(&topology);
			c->IAGetInputLayout(&layout);
			c->IAGetVertexBuffers(0, 1, &vertices, &stride, &offset);
			c->IAGetIndexBuffer(&indices, &indexFormat, &indexOffset);
			vsCount = psCount = gsCount = hsCount = dsCount = csCount = kInstances;
			c->VSGetShader(&vs, vsClass, &vsCount);
			c->PSGetShader(&ps, psClass, &psCount);
			c->GSGetShader(&gs, gsClass, &gsCount);
			c->HSGetShader(&hs, hsClass, &hsCount);
			c->DSGetShader(&ds, dsClass, &dsCount);
			c->CSGetShader(&cs, csClass, &csCount);
			c->VSGetConstantBuffers(0, 1, &constants);
			c->PSGetShaderResources(0, 1, &texture);
			c->PSGetSamplers(0, 1, &sampler);
		}
		~SavedState()
		{
			UINT first = 0, colors = kTargets;
			while (first < kViews && !views[first]) ++first;
			while (colors && !targets[colors - 1]) --colors;
			if (first == kViews) {
				c->OMSetRenderTargets(kTargets, targets, depth);
			} else {
				UINT keep[kViews];
				std::fill(std::begin(keep), std::end(keep), ~0u);  // 数えている値は、そのまま
				c->OMSetRenderTargetsAndUnorderedAccessViews(colors, targets, depth, first, kViews - first, views + first, keep);
			}
			c->OMSetBlendState(blend, factor, mask);
			c->OMSetDepthStencilState(depthState, stencil);
			c->RSSetState(raster);
			c->RSSetViewports(viewportCount, viewports);
			c->IASetPrimitiveTopology(topology);
			c->IASetInputLayout(layout);
			c->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
			c->IASetIndexBuffer(indices, indexFormat, indexOffset);
			c->VSSetShader(vs, vsClass, vsCount);
			c->PSSetShader(ps, psClass, psCount);
			c->GSSetShader(gs, gsClass, gsCount);
			c->HSSetShader(hs, hsClass, hsCount);
			c->DSSetShader(ds, dsClass, dsCount);
			c->CSSetShader(cs, csClass, csCount);
			c->VSSetConstantBuffers(0, 1, &constants);
			c->PSSetShaderResources(0, 1, &texture);
			c->PSSetSamplers(0, 1, &sampler);
			for (auto* const t : targets) Release(t);
			for (auto* const v : views) Release(v);
			Release(depth); Release(blend); Release(depthState); Release(raster); Release(layout); Release(vertices); Release(indices);
			Release(vs); Release(ps); Release(gs); Release(hs); Release(ds); Release(cs); Release(constants); Release(texture); Release(sampler);
			for (auto* const list : { vsClass, psClass, gsClass, hsClass, dsClass, csClass }) for (UINT i = 0; i < kInstances; ++i) Release(list[i]);
		}
		SavedState(const SavedState&) = delete;
		SavedState& operator=(const SavedState&) = delete;

	private:
		static constexpr UINT kTargets = D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, kViewports = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE, kInstances = 4, kViews = D3D11_PS_CS_UAV_REGISTER_COUNT;
		static void Release(IUnknown* a_object) { if (a_object) a_object->Release(); }

		ID3D11DeviceContext*      c;
		ID3D11RenderTargetView*   targets[kTargets]{};
		ID3D11UnorderedAccessView* views[kViews]{};
		ID3D11DepthStencilView*   depth{ nullptr };
		ID3D11BlendState*         blend{ nullptr };
		float                     factor[4]{};
		UINT                      mask{ 0 };
		ID3D11DepthStencilState*  depthState{ nullptr };
		UINT                      stencil{ 0 };
		ID3D11RasterizerState*    raster{ nullptr };
		UINT                      viewportCount{ 0 };
		D3D11_VIEWPORT            viewports[kViewports]{};
		D3D11_PRIMITIVE_TOPOLOGY  topology{};
		ID3D11InputLayout*        layout{ nullptr };
		ID3D11Buffer *            vertices{ nullptr }, *indices{ nullptr }, *constants{ nullptr };
		UINT                      stride{ 0 }, offset{ 0 }, indexOffset{ 0 };
		DXGI_FORMAT               indexFormat{};
		ID3D11VertexShader*       vs{ nullptr };
		ID3D11PixelShader*        ps{ nullptr };
		ID3D11GeometryShader*     gs{ nullptr };
		ID3D11HullShader*         hs{ nullptr };
		ID3D11DomainShader*       ds{ nullptr };
		ID3D11ComputeShader*      cs{ nullptr };
		ID3D11ClassInstance *     vsClass[kInstances]{}, *psClass[kInstances]{}, *gsClass[kInstances]{}, *hsClass[kInstances]{}, *dsClass[kInstances]{}, *csClass[kInstances]{};
		UINT                      vsCount{ 0 }, psCount{ 0 }, gsCount{ 0 }, hsCount{ 0 }, dsCount{ 0 }, csCount{ 0 };
		ID3D11ShaderResourceView* texture{ nullptr };
		ID3D11SamplerState*       sampler{ nullptr };
	};
}
