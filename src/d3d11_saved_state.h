#pragma once
// 画面に重ねて描く間、D3D11 の描画の状態を保存して戻す。自作。
//   SavedState          OSD(src/displaytweaks/osd.cpp)用。SpriteBatch(DirectXTK oct2025 の PrepareForRendering と RenderBatch)と OSD が替える状態
//   SavedStateForImGui  メニュー(src/menuframework/host.cpp)用。ImGui の DX11 の裏方(1.92.9)とメニューが替える状態のうち、裏方が自分で戻さないもの
// ゲームは自分の設定した状態を覚えていて、同じ値は設定し直さないので、必ず戻す。
// 替えない状態は保存しない(API の呼び出しを増やさない)。全部の状態が元に戻ることは、tests/d3d11_state_snapshot.h で確かめる。
#include <d3d11.h>

#include <algorithm>
#include <iterator>

namespace skyshim
{
	namespace detail
	{
		inline void Release(IUnknown* a_object) { if (a_object) a_object->Release(); }

		// 描く先。どちらも OMSetRenderTargets を呼ぶ。UAV は、それで外れるので、付いていれば戻す。
		class SavedTargets
		{
		public:
			explicit SavedTargets(ID3D11DeviceContext* a_context) : c(a_context) { c->OMGetRenderTargetsAndUnorderedAccessViews(kTargets, targets, &depth, 0, kViews, views); }
			SavedTargets(const SavedTargets&) = delete;
			SavedTargets& operator=(const SavedTargets&) = delete;

			// テクスチャより先に戻す(描いた先をテクスチャとして戻すときに、まだ描く先に付いていると、D3D11 が外してしまう)。
			void Restore()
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
				for (auto* const t : targets) Release(t);
				for (auto* const v : views) Release(v);
				Release(depth);
			}

		private:
			static constexpr UINT kTargets = D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, kViews = D3D11_PS_CS_UAV_REGISTER_COUNT;

			ID3D11DeviceContext*       c;
			ID3D11RenderTargetView*    targets[kTargets]{};
			ID3D11UnorderedAccessView* views[kViews]{};
			ID3D11DepthStencilView*    depth{ nullptr };
		};

		// シェーダー 1 つと、そのクラスのインスタンス。
		template <class T, void (__stdcall ID3D11DeviceContext::*Get)(T**, ID3D11ClassInstance**, UINT*), void (__stdcall ID3D11DeviceContext::*Set)(T*, ID3D11ClassInstance* const*, UINT)>
		class SavedShader
		{
		public:
			explicit SavedShader(ID3D11DeviceContext* a_context) { (a_context->*Get)(&shader, instances, &count); }
			void Restore(ID3D11DeviceContext* a_context)
			{
				(a_context->*Set)(shader, instances, count);
				Release(shader);
				for (UINT i = 0; i < count; ++i) Release(instances[i]);
			}

		private:
			T*                   shader{ nullptr };
			ID3D11ClassInstance* instances[4]{};
			UINT                 count{ 4 };
		};
		using C = ID3D11DeviceContext;
		using SavedVS = SavedShader<ID3D11VertexShader, &C::VSGetShader, &C::VSSetShader>;
		using SavedPS = SavedShader<ID3D11PixelShader, &C::PSGetShader, &C::PSSetShader>;
		using SavedGS = SavedShader<ID3D11GeometryShader, &C::GSGetShader, &C::GSSetShader>;
		using SavedHS = SavedShader<ID3D11HullShader, &C::HSGetShader, &C::HSSetShader>;
		using SavedDS = SavedShader<ID3D11DomainShader, &C::DSGetShader, &C::DSSetShader>;
		using SavedCS = SavedShader<ID3D11ComputeShader, &C::CSGetShader, &C::CSSetShader>;
	}

	// SpriteBatch は、シザー矩形とコンピュートシェーダーを替えない。頂点バッファ、定数、テクスチャ、サンプラーは 0 番だけを替える。
	class SavedState
	{
	public:
		explicit SavedState(ID3D11DeviceContext* a_context) : c(a_context), targets(c), vs(c), ps(c), gs(c), hs(c), ds(c)
		{
			c->OMGetBlendState(&blend, factor, &mask);
			c->OMGetDepthStencilState(&depthState, &stencil);
			c->RSGetState(&raster);
			c->RSGetViewports(&viewportCount, viewports);
			c->IAGetPrimitiveTopology(&topology);
			c->IAGetInputLayout(&layout);
			c->IAGetVertexBuffers(0, 1, &vertices, &stride, &offset);
			c->IAGetIndexBuffer(&indices, &indexFormat, &indexOffset);
			c->VSGetConstantBuffers(0, 1, &constants);
			c->PSGetShaderResources(0, 1, &texture);
			c->PSGetSamplers(0, 1, &sampler);
		}
		~SavedState()
		{
			targets.Restore();
			c->OMSetBlendState(blend, factor, mask);
			c->OMSetDepthStencilState(depthState, stencil);
			c->RSSetState(raster);
			c->RSSetViewports(viewportCount, viewports);
			c->IASetPrimitiveTopology(topology);
			c->IASetInputLayout(layout);
			c->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
			c->IASetIndexBuffer(indices, indexFormat, indexOffset);
			vs.Restore(c); ps.Restore(c); gs.Restore(c); hs.Restore(c); ds.Restore(c);
			c->VSSetConstantBuffers(0, 1, &constants);
			c->PSSetShaderResources(0, 1, &texture);
			c->PSSetSamplers(0, 1, &sampler);
			for (IUnknown* const o : std::initializer_list<IUnknown*>{ blend, depthState, raster, layout, vertices, indices, constants, texture, sampler }) detail::Release(o);
		}
		SavedState(const SavedState&) = delete;
		SavedState& operator=(const SavedState&) = delete;

	private:
		ID3D11DeviceContext*      c;
		detail::SavedTargets      targets;
		detail::SavedVS           vs;
		detail::SavedPS           ps;
		detail::SavedGS           gs;
		detail::SavedHS           hs;
		detail::SavedDS           ds;
		ID3D11BlendState*         blend{ nullptr };
		float                     factor[4]{};
		UINT                      mask{ 0 };
		ID3D11DepthStencilState*  depthState{ nullptr };
		UINT                      stencil{ 0 };
		ID3D11RasterizerState*    raster{ nullptr };
		UINT                      viewportCount{ D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE };
		D3D11_VIEWPORT            viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
		D3D11_PRIMITIVE_TOPOLOGY  topology{};
		ID3D11InputLayout*        layout{ nullptr };
		ID3D11Buffer *            vertices{ nullptr }, *indices{ nullptr }, *constants{ nullptr };
		UINT                      stride{ 0 }, offset{ 0 }, indexOffset{ 0 };
		DXGI_FORMAT               indexFormat{};
		ID3D11ShaderResourceView* texture{ nullptr };
		ID3D11SamplerState*       sampler{ nullptr };
	};

	// ImGui の裏方は、シザー矩形とビューポート(どちらも 16 個まで)、ラスタライザー、ブレンド、深度、入力、VS、PS、GS と、その 0 番のものを自分で戻す。ここで戻すのは、次のもの。
	//   - 描く先(こちらが替える)と、裏方が外したままにする HS、DS、CS
	//   - テクスチャの 0 番: 描く先と同じ画像なら、描く先を替えたときに D3D11 が外すので、裏方が保存するときには、もう無い
	class SavedStateForImGui
	{
	public:
		explicit SavedStateForImGui(ID3D11DeviceContext* a_context) : c(a_context), targets(c), hs(c), ds(c), cs(c)
		{
			c->PSGetShaderResources(0, 1, &texture);
		}
		~SavedStateForImGui()
		{
			targets.Restore();
			hs.Restore(c); ds.Restore(c); cs.Restore(c);
			c->PSSetShaderResources(0, 1, &texture);
			detail::Release(texture);
		}
		SavedStateForImGui(const SavedStateForImGui&) = delete;
		SavedStateForImGui& operator=(const SavedStateForImGui&) = delete;

	private:
		ID3D11DeviceContext*      c;
		detail::SavedTargets      targets;
		detail::SavedHS           hs;
		detail::SavedDS           ds;
		detail::SavedCS           cs;
		ID3D11ShaderResourceView* texture{ nullptr };
	};
}
