#pragma once
// D3D11 のタイムスタンプで、GPU の時間を測る。結果は後のフレームで、待たずに読む。まだ無ければ捨てる。
// 全部の関数を、描画のスレッド(直接コンテキストを使うスレッド)から呼ぶ。
#include <array>
#include <cstdint>

struct ID3D11DeviceContext;
struct ID3D11Query;

namespace skyshim::renderperf
{
	class GpuTimer
	{
	public:
		static constexpr std::uint32_t kKinds = 2;
		static constexpr std::uint32_t kSpans = 8;   // 1 フレームに測る区間の数の上限
		static constexpr std::uint32_t kFrames = 8;  // 輪の長さ
		static constexpr std::uint32_t kNone = ~0u;

		struct Result
		{
			std::uint64_t         tag{ 0 };
			std::array<float, kKinds> ms{};
		};

		// クエリを全部作る。失敗したら false で、このあとの呼び出しは何もしない。
		bool Create(void* a_device, void* a_context);
		void BeginFrame(std::uint64_t a_tag);
		void EndFrame();
		std::uint32_t Begin(std::uint32_t a_kind);
		void          End(std::uint32_t a_span);
		// 読める結果を 1 つ取り出す。無ければ false。
		bool Poll(Result& a_result);
		// 捨てたフレームの数(輪が空かなかった、周波数が変わった、区間が多すぎた)。
		[[nodiscard]] std::uint32_t Dropped() const { return _dropped; }

	private:
		struct Span { ID3D11Query* begin{}; ID3D11Query* end{}; std::uint32_t kind{}; bool closed{}; };
		struct Frame
		{
			ID3D11Query*              disjoint{};
			std::array<Span, kSpans>  spans{};
			std::uint32_t             count{};
			std::uint64_t             tag{};
			bool                      pending{};
			bool                      bad{};
		};

		ID3D11DeviceContext*       _context{};
		std::array<Frame, kFrames> _frames{};
		std::uint32_t              _write{};
		std::uint32_t              _read{};
		Frame*                     _current{};
		std::uint32_t              _dropped{};
	};
}
