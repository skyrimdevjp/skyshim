#include "osd.h"

#include <dxgi1_4.h>
#include <wrl/client.h>

#include <directxtk/CommonStates.h>
#include <directxtk/SpriteBatch.h>
#include <directxtk/SpriteFont.h>

#include <algorithm>
#include <array>
#include <cwchar>
#include <exception>
#include <filesystem>

namespace skyshim::displaytweaks
{
	namespace
	{
		using Microsoft::WRL::ComPtr;

		// SpriteBatch(DirectXTK oct2025 の PrepareForRendering と RenderBatch)と、こちらが替える状態だけを保存する。ゲームは自分の設定した状態を
		// 覚えていて、同じ値は設定し直さないので、必ず戻す。UAV は、OMSetRenderTargets を呼ぶと外れるので、付いていれば戻す。
		// 保存しないもの: シザー矩形(替えない。SpriteBatch のラスタライザーはシザーを使わない)、2 番目以降の頂点バッファ・定数・テクスチャ・サンプラー、計算シェーダー。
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
				vsCount = psCount = gsCount = hsCount = dsCount = kInstances;
				c->VSGetShader(&vs, vsClass, &vsCount);
				c->PSGetShader(&ps, psClass, &psCount);
				c->GSGetShader(&gs, gsClass, &gsCount);
				c->HSGetShader(&hs, hsClass, &hsCount);
				c->DSGetShader(&ds, dsClass, &dsCount);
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
				c->VSSetConstantBuffers(0, 1, &constants);
				c->PSSetShaderResources(0, 1, &texture);
				c->PSSetSamplers(0, 1, &sampler);
				for (auto* const t : targets) Release(t);
				for (auto* const v : views) Release(v);
				Release(depth); Release(blend); Release(depthState); Release(raster); Release(layout); Release(vertices); Release(indices);
				Release(vs); Release(ps); Release(gs); Release(hs); Release(ds); Release(constants); Release(texture); Release(sampler);
				for (auto* const list : { vsClass, psClass, gsClass, hsClass, dsClass }) for (UINT i = 0; i < kInstances; ++i) Release(list[i]);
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
			ID3D11ClassInstance *     vsClass[kInstances]{}, *psClass[kInstances]{}, *gsClass[kInstances]{}, *hsClass[kInstances]{}, *dsClass[kInstances]{};
			UINT                      vsCount{ 0 }, psCount{ 0 }, gsCount{ 0 }, hsCount{ 0 }, dsCount{ 0 };
			ID3D11ShaderResourceView* texture{ nullptr };
			ID3D11SamplerState*       sampler{ nullptr };
		};
	}

	struct Osd::Impl
	{
		OsdSettings                            settings;
		LogFn                                  log{ nullptr };
		ID3D11DeviceContext*                   context{ nullptr };
		std::unique_ptr<DirectX::CommonStates> states;
		std::unique_ptr<DirectX::SpriteBatch>  batch;
		std::unique_ptr<DirectX::SpriteFont>   font;
		ComPtr<IDXGIAdapter3>                  adapter;

		std::array<LineFn, 8> lines{};
		std::size_t           lineCount{ 0 }, ownLines{ 0 };
		float                 scaleX{ 1.0f }, scaleY{ 1.0f };
		wchar_t               text[512]{};
		float                 textWidth{ 0.0f }, textHeight{ 0.0f }, widest{ 0.0f };

		bool          broken{ false };
		int           warmup{ 2 };  // 出し始めの 2 回は、時刻を数え直すだけで描かない
		double        last{ 0.0 };
		std::uint64_t frames{ 0 }, lastFrames{ 0 };

		void Append(const wchar_t* a_line)
		{
			if (!a_line[0]) return;
			if (text[0]) wcscat_s(text, L"\n");
			if (wcslen(text) + wcslen(a_line) + 2 < std::size(text)) wcscat_s(text, a_line);
		}

		void Update(double a_frameSeconds)
		{
			text[0] = 0;
			wchar_t    line[64];
			const auto show = settings.show;
			if (show & (OsdSettings::kFps | OsdSettings::kBareFps)) {
				swprintf_s(line, show & OsdSettings::kBareFps ? L"%.1f" : L"FPS: %.1f", a_frameSeconds > 0.0 ? 1.0 / a_frameSeconds : 0.0);
				Append(line);
			}
			if (show & (OsdSettings::kFrametime | OsdSettings::kBareFrametime)) {
				swprintf_s(line, show & OsdSettings::kBareFrametime ? L"%.2f" : L"Frametime: %.2f ms", a_frameSeconds * 1000.0);
				Append(line);
			}
			if (show & OsdSettings::kCounter) {
				swprintf_s(line, L"Frames: %llu", static_cast<unsigned long long>(frames));
				Append(line);
			}
			if ((show & OsdSettings::kVram) && adapter) {
				DXGI_QUERY_VIDEO_MEMORY_INFO info{};
				if (SUCCEEDED(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) swprintf_s(line, L"VRAM: %llu/%llu", info.CurrentUsage >> 20, info.Budget >> 20);
				else swprintf_s(line, L"VRAM: QUERY ERROR");
				Append(line);
			}
			for (std::size_t i = 0; i < lineCount; ++i) {
				line[0] = 0;
				lines[i](line, std::size(line));
				Append(line);
			}
			const auto size = font->MeasureString(text, false);
			textWidth = DirectX::XMVectorGetX(size) * scaleX;
			textHeight = DirectX::XMVectorGetY(size) * scaleY;
			widest = (std::max)(widest, textWidth);  // 右揃えのとき、桁が変わるたびに左右へ動かないように、広がるだけにする
		}

		// 描く先の大きさ。画面を作り直すと、同じアドレスで大きさの違うものになり得るので、覚えずに毎回聞く(GPU は待たない)。
		static bool Measure(ID3D11RenderTargetView* a_target, float& width, float& height)
		{
			ComPtr<ID3D11Resource>  resource;
			ComPtr<ID3D11Texture2D> texture;
			a_target->GetResource(&resource);
			if (!resource || FAILED(resource.As(&texture))) return false;
			D3D11_TEXTURE2D_DESC desc;
			texture->GetDesc(&desc);
			width = static_cast<float>(desc.Width);
			height = static_cast<float>(desc.Height);
			return true;
		}

		void Draw(ID3D11RenderTargetView* a_target)
		{
			float width, height;
			if (!Measure(a_target, width, height)) return;
			const auto&      s = settings;
			const bool       right = s.align == 2 || s.align == 4, bottom = s.align >= 3;
			const float      x = right ? width - widest - s.offsetX : s.offsetX, y = bottom ? height - textHeight - s.offsetY : s.offsetY, o = s.outline;
			const SavedState saved(context);
			context->OMSetRenderTargets(1, &a_target, nullptr);
			const D3D11_VIEWPORT viewport{ 0.0f, 0.0f, width, height, 0.0f, 1.0f };
			context->RSSetViewports(1, &viewport);
			context->GSSetShader(nullptr, nullptr, 0);
			context->HSSetShader(nullptr, nullptr, 0);
			context->DSSetShader(nullptr, nullptr, 0);
			const DirectX::XMFLOAT2   origin{ 0.0f, 0.0f }, scale{ scaleX, scaleY };
			const DirectX::XMVECTORF32 fill{ { { s.color[0], s.color[1], s.color[2], s.color[3] } } }, edge{ { { s.outlineColor[0], s.outlineColor[1], s.outlineColor[2], s.outlineColor[3] } } };
			batch->Begin(DirectX::SpriteSortMode_Deferred, states->NonPremultiplied());
			if (o != 0.0f) for (const auto& d : { DirectX::XMFLOAT2{ o, o }, { -o, o }, { -o, -o }, { o, -o } }) font->DrawString(batch.get(), text, DirectX::XMFLOAT2{ x + d.x, y + d.y }, edge, 0.0f, origin, scale);
			font->DrawString(batch.get(), text, DirectX::XMFLOAT2{ x, y }, fill, 0.0f, origin, scale);
			batch->End();
		}

		void Fail(const char* a_what)
		{
			broken = true;
			log("DISPLAY_TWEAKS OSD=off (%s)", a_what);
		}
	};

	Osd::Osd() = default;
	Osd::~Osd() = default;

	bool Osd::Create(ID3D11Device* a_device, ID3D11DeviceContext* a_context, const OsdSettings& a_settings, const void* a_font, std::size_t a_fontSize, float a_stretchX, float a_stretchY, LogFn a_log)
	{
		_impl.reset();
		if (!a_device || !a_context) { a_log("DISPLAY_TWEAKS OSD=off (no device)"); return false; }
		auto impl = std::make_unique<Impl>();
		auto& i = *impl;
		i.settings = a_settings;
		i.log = a_log;
		i.context = a_context;
		i.scaleX = a_settings.scaleX * (a_settings.scaleToWindow ? a_stretchX : 1.0f);
		i.scaleY = a_settings.scaleY * (a_settings.scaleToWindow ? a_stretchY : 1.0f);
		try {
			i.states = std::make_unique<DirectX::CommonStates>(a_device);
			i.batch = std::make_unique<DirectX::SpriteBatch>(a_context);
			if (!a_settings.fontFile.empty()) {
				try {
					i.font = std::make_unique<DirectX::SpriteFont>(a_device, (std::filesystem::path(L"Data\\SKSE\\Plugins\\SDTFonts") / a_settings.fontFile).c_str());
				} catch (const std::exception& e) {
					a_log("DISPLAY_TWEAKS warning: the OSD font %s cannot be loaded (%s), using the built-in font", a_settings.fontFile.c_str(), e.what());
				}
			}
			if (!i.font) i.font = std::make_unique<DirectX::SpriteFont>(a_device, static_cast<const std::uint8_t*>(a_font), a_fontSize);
			if (i.font->ContainsCharacter(L'?')) i.font->SetDefaultCharacter(L'?');  // フォントに無い文字で、描画を失敗させない
		} catch (const std::exception& e) {
			a_log("DISPLAY_TWEAKS OSD=off (%s)", e.what());
			return false;
		}
		const auto show = a_settings.show;
		if (show & OsdSettings::kVram) {
			ComPtr<IDXGIDevice>  device;
			ComPtr<IDXGIAdapter> adapter;
			if (FAILED(a_device->QueryInterface(IID_PPV_ARGS(&device))) || FAILED(device->GetAdapter(&adapter)) || FAILED(adapter.As(&i.adapter))) a_log("DISPLAY_TWEAKS warning: the OSD cannot show the video memory (DXGI 1.4 is needed)");
		}
		i.ownLines = ((show & (OsdSettings::kFps | OsdSettings::kBareFps)) != 0) + ((show & (OsdSettings::kFrametime | OsdSettings::kBareFrametime)) != 0) + ((show & OsdSettings::kCounter) != 0) + (i.adapter != nullptr);
		_impl = std::move(impl);
		_visible.store(a_settings.initiallyOn);
		return true;
	}

	void Osd::AddLine(LineFn a_line)
	{
		if (_impl && _impl->lineCount < _impl->lines.size()) _impl->lines[_impl->lineCount++] = a_line;
	}

	void Osd::Draw(ID3D11RenderTargetView* a_target)
	{
		if (!_impl || _impl->broken || _impl->warmup || !a_target || !_impl->text[0] || !_visible.load(std::memory_order_relaxed)) return;
		try {
			_impl->Draw(a_target);
		} catch (const std::exception& e) {
			_impl->Fail(e.what());
		}
	}

	void Osd::EndFrame(double a_seconds)
	{
		if (!_impl || _impl->broken) return;
		auto& i = *_impl;
		++i.frames;
		if (!_visible.load(std::memory_order_relaxed)) { i.warmup = 2; return; }
		if (!i.warmup && a_seconds - i.last < i.settings.interval) return;
		const double frame = (a_seconds - i.last) / static_cast<double>(i.frames - i.lastFrames);
		i.last = a_seconds;
		i.lastFrames = i.frames;
		if (i.warmup == 2) { i.warmup = 1; return; }
		try {
			if (i.settings.autoScale) {
				// 行の数で、文字を小さくする(最初の 1 回だけ)。
				const auto  count = i.ownLines + i.lineCount;
				const float s = count > 2 ? 0.6f : count > 1 ? 0.7f : 1.0f;
				i.scaleX *= s;
				i.scaleY *= s;
				i.settings.autoScale = false;
			}
			i.warmup = 0;
			i.Update(frame);
		} catch (const std::exception& e) {
			i.Fail(e.what());
		}
	}

	const wchar_t* Osd::text() const { return _impl ? _impl->text : L""; }
}
