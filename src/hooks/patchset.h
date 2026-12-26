#pragma once
// 割り込みの適用、検査、復旧(docs/DISPLAY_TWEAKS_SPS_PLAN.md の 3 章)。内蔵の SSE Display Tweaks と renderperf が使う。
// ゲームにも CommonLib にも依存しない(tests/hooks_patchset_test.cpp で、ゲーム無しで確かめる)。
#include <array>
#include <cstddef>
#include <cstdint>

namespace skyshim::hooks
{
	using LogFn = void (*)(const char*, ...);

	enum class State
	{
		kNotApplied,  // 1 バイトも書いていない、または全部を元に戻して確かめた。外部の DLL を読み込んでよい
		kApplied,     // 全部を書いて確かめた。機能を動かすか休ませるかは、使う側が決める(休むときは、割り込みから元の処理を呼ぶ)
		kCorrupted,   // 元に戻せない、または確かめられない。続けてはいけない
	};

	// 1 つの機能の割り込みの組。記録は組ごとに持ち、ほかの組と共用しない。
	// 使い方: Add* → Prepare(ここまでゲームのコードに触らない)→ 使う側の失敗しうる準備 → Commit。
	class PatchSet
	{
	public:
		static constexpr std::size_t kMaxSites = 48;

		explicit PatchSet(const char* a_name) : _name(a_name) {}
		PatchSet(const PatchSet&) = delete;
		PatchSet& operator=(const PatchSet&) = delete;

		// call rel32(E8)の飛び先を a_hook に替える。a_expected は元の飛び先。元の飛び先は、書く前に *a_original へ入れる。
		void AddCall(const char* a_label, std::uintptr_t a_site, std::uintptr_t a_expected, const void* a_hook, std::uintptr_t* a_original);
		// 仮想関数表などの、8 バイトのポインターを a_hook に替える。
		void AddPointer(const char* a_label, std::uintptr_t a_slot, std::uintptr_t a_expected, const void* a_hook, std::uintptr_t* a_original);

		// 全部の場所を検査し、中継コードを作る。1 つでも想定と違えば false(何も書かない。知らない飛び先は上書きしない)。
		bool Prepare(LogFn a_log);
		// 書く。途中で失敗したら、逆の順に戻す。メモリの確保はしない。失敗したあとに呼び直しても、何もしない。
		State Commit(LogFn a_log);
		// 自分が書いた場所が、今も自分の書いたとおりか。違う場所をログに書く。戻しも書き直しもしない。
		bool StillOurs(LogFn a_log) const;

		[[nodiscard]] State state() const { return _state; }
		[[nodiscard]] std::size_t size() const { return _count; }

	private:
		struct Site
		{
			const char*                 label{ nullptr };
			std::uintptr_t              address{ 0 };
			std::uintptr_t              expected{ 0 };
			std::uintptr_t              hook{ 0 };
			std::uintptr_t*             original{ nullptr };
			std::size_t                 size{ 0 };
			std::array<std::uint8_t, 8> before{};
			std::array<std::uint8_t, 8> after{};
		};

		void Add(const Site& a_site);
		bool RollBack(std::size_t a_written, LogFn a_log);

		const char*                 _name;
		std::array<Site, kMaxSites> _sites{};
		std::size_t                 _count{ 0 };
		bool                        _overflow{ false };
		bool                        _prepared{ false };
		State                       _state{ State::kNotApplied };
	};

	// a_address がある DLL または EXE の名前(無ければ "(no module)")。a_out に書く。
	void DescribeAddress(std::uintptr_t a_address, char* a_out, std::size_t a_size);

	namespace test
	{
		// a_nth 番目(0 から)の書き込みを失敗させる。a_failRollback なら、戻す書き込みも失敗させる。-1 で無効。
		void InjectWriteFailure(int a_nth, bool a_failRollback);
	}
}
