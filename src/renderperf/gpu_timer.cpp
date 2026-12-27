#include "gpu_timer.h"

#include <d3d11.h>

namespace skyshim::renderperf
{
	// クエリとコンテキストは、プロセスの終わりまで持ち続ける(計測のときだけ作る)。
	bool GpuTimer::Create(void* a_device, void* a_context)
	{
		auto* const device = static_cast<ID3D11Device*>(a_device);
		if (!device || !a_context) return false;
		const D3D11_QUERY_DESC disjoint{ D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
		const D3D11_QUERY_DESC stamp{ D3D11_QUERY_TIMESTAMP, 0 };
		for (auto& f : _frames) {
			if (FAILED(device->CreateQuery(&disjoint, &f.disjoint))) return false;
			for (auto& s : f.spans)
				if (FAILED(device->CreateQuery(&stamp, &s.begin)) || FAILED(device->CreateQuery(&stamp, &s.end))) return false;
		}
		_context = static_cast<ID3D11DeviceContext*>(a_context);
		return true;
	}

	void GpuTimer::BeginFrame(std::uint64_t a_tag)
	{
		if (!_context || _current) return;
		auto& f = _frames[_write];
		if (f.pending) { ++_dropped; return; }
		f.count = 0;
		f.tag = a_tag;
		f.bad = false;
		_context->Begin(f.disjoint);
		_current = &f;
	}

	void GpuTimer::EndFrame()
	{
		if (!_current) return;
		_context->End(_current->disjoint);
		for (std::uint32_t i = 0; i < _current->count; ++i) _current->bad |= !_current->spans[i].closed;
		_current->pending = true;
		_current = nullptr;
		_write = (_write + 1) % kFrames;
	}

	std::uint32_t GpuTimer::Begin(std::uint32_t a_kind)
	{
		if (!_current) return kNone;
		if (_current->count == kSpans) { _current->bad = true; return kNone; }
		auto& s = _current->spans[_current->count];
		s.kind = a_kind;
		s.closed = false;
		_context->End(s.begin);
		return _current->count++;
	}

	void GpuTimer::End(std::uint32_t a_span)
	{
		if (!_current || a_span >= _current->count) return;
		_context->End(_current->spans[a_span].end);
		_current->spans[a_span].closed = true;
	}

	bool GpuTimer::Poll(Result& a_result)
	{
		while (_context && _frames[_read].pending) {
			auto& f = _frames[_read];
			D3D11_QUERY_DATA_TIMESTAMP_DISJOINT d{};
			const HRESULT hr = _context->GetData(f.disjoint, &d, sizeof(d), D3D11_ASYNC_GETDATA_DONOTFLUSH);
			if (hr == S_FALSE) return false;
			bool ok = hr == S_OK && !d.Disjoint && d.Frequency && !f.bad;
			a_result = {};
			a_result.tag = f.tag;
			for (std::uint32_t i = 0; ok && i < f.count; ++i) {
				UINT64 b = 0, e = 0;
				ok = _context->GetData(f.spans[i].begin, &b, sizeof(b), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
				     _context->GetData(f.spans[i].end, &e, sizeof(e), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && e >= b;
				if (ok) a_result.ms[f.spans[i].kind] += static_cast<float>(static_cast<double>(e - b) * 1000.0 / static_cast<double>(d.Frequency));
			}
			f.pending = false;
			_read = (_read + 1) % kFrames;
			if (ok) return true;
			++_dropped;
		}
		return false;
	}
}
