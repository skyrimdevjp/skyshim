// src/hooks/patchset の確認(ゲーム無し)。戻り値 0 が合格。
#include "hooks/patchset.h"

#include <Windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <thread>

using namespace skyshim::hooks;

namespace
{
	int  g_failed = 0;
	char g_last[4096];

	void Log(const char* a_fmt, ...)
	{
		va_list a;
		va_start(a, a_fmt);
		vsnprintf(g_last, sizeof(g_last), a_fmt, a);
		va_end(a);
		printf("    %s\n", g_last);
	}

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++g_failed; } } while (0)

	std::uintptr_t g_original[4]{};
	std::atomic<int> g_hits{ 0 };

	int __fastcall Hook0(int a) { ++g_hits; return reinterpret_cast<int(__fastcall*)(int)>(g_original[0])(a) + 100; }
	int __fastcall Hook1(int a) { ++g_hits; return reinterpret_cast<int(__fastcall*)(int)>(g_original[1])(a) + 1000; }

	// 小さな模型: 対象の関数 T(a) = a + 1 と、それを呼ぶ関数 F(a) = T(a)。call の位置は、a_align で 8 バイト境界との関係を変えられる。
	struct Image
	{
		std::uint8_t*   page;
		std::uintptr_t  target, function, site;
		std::uintptr_t* slot;

		explicit Image(std::size_t a_align)
		{
			page = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
			memset(page, 0xCC, 8192);
			const std::uint8_t t[] = { 0x8D, 0x41, 0x01, 0xC3 };  // lea eax,[rcx+1]; ret
			memcpy(page, t, sizeof(t));
			target = reinterpret_cast<std::uintptr_t>(page);
			std::uint8_t* f = page + 64 + a_align;
			const std::uint8_t prologue[] = { 0x48, 0x83, 0xEC, 0x28 };
			const std::uint8_t epilogue[] = { 0x48, 0x83, 0xC4, 0x28, 0xC3 };
			memcpy(f, prologue, 4);
			site = reinterpret_cast<std::uintptr_t>(f + 4);
			f[4] = 0xE8;
			const std::int32_t rel = static_cast<std::int32_t>(target - (site + 5));
			memcpy(f + 5, &rel, 4);
			memcpy(f + 9, epilogue, 5);
			function = reinterpret_cast<std::uintptr_t>(f);
			slot = reinterpret_cast<std::uintptr_t*>(page + 4096);
			*slot = target;
			DWORD old;
			VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old);
			VirtualProtect(page + 4096, 4096, PAGE_READONLY, &old);
		}
		int Call(int a) const { return reinterpret_cast<int(__fastcall*)(int)>(function)(a); }
		DWORD Protect(std::uintptr_t a) const { MEMORY_BASIC_INFORMATION m{}; VirtualQuery(reinterpret_cast<void*>(a), &m, sizeof(m)); return m.Protect; }
	};

	void Fill(PatchSet& a_set, const Image& a_image)
	{
		a_set.AddCall("call", a_image.site, a_image.target, &Hook0, &g_original[0]);
		a_set.AddPointer("slot", reinterpret_cast<std::uintptr_t>(a_image.slot), a_image.target, &Hook1, &g_original[1]);
	}

	void Normal(std::size_t a_align)
	{
		printf("normal, align %zu\n", a_align);
		Image    im(a_align);
		PatchSet set("test");
		Fill(set, im);
		CHECK(set.Prepare(Log));
		CHECK(im.Call(1) == 2);  // Prepare は何も書かない
		CHECK(set.Commit(Log) == State::kApplied);
		CHECK(im.Call(1) == 102);
		CHECK(reinterpret_cast<int(__fastcall*)(int)>(*im.slot)(1) == 1002);
		CHECK(im.Protect(im.site) == PAGE_EXECUTE_READ);
		CHECK(im.Protect(reinterpret_cast<std::uintptr_t>(im.slot)) == PAGE_READONLY);
		CHECK(set.StillOurs(Log));
		// ほかの誰かが後から替えたら、見つける(戻さない)。
		DWORD old;
		VirtualProtect(im.slot, 8, PAGE_READWRITE, &old);
		*im.slot = reinterpret_cast<std::uintptr_t>(&GetTickCount);
		CHECK(!set.StillOurs(Log));
		CHECK(*im.slot == reinterpret_cast<std::uintptr_t>(&GetTickCount));
	}

	void UnknownTarget()
	{
		printf("unknown target\n");
		Image im(0);
		DWORD old;
		VirtualProtect(im.slot, 8, PAGE_READWRITE, &old);
		*im.slot = reinterpret_cast<std::uintptr_t>(&GetTickCount);
		PatchSet set("test");
		Fill(set, im);
		CHECK(!set.Prepare(Log));
		CHECK(strstr(g_last, "not overwritten") != nullptr);
		CHECK(set.Commit(Log) == State::kNotApplied);
		CHECK(im.Call(1) == 2);
	}

	void Failure(int a_nth, bool a_rollbackFails, State a_expected)
	{
		printf("write %d fails, rollback %s\n", a_nth, a_rollbackFails ? "fails" : "works");
		Image    im(0);
		PatchSet set("test");
		Fill(set, im);
		CHECK(set.Prepare(Log));
		test::InjectWriteFailure(a_nth, a_rollbackFails);
		CHECK(set.Commit(Log) == a_expected);
		test::InjectWriteFailure(-1, false);
		if (a_expected == State::kNotApplied) {
			CHECK(im.Call(1) == 2);
			CHECK(*im.slot == im.target);
		}
		CHECK(set.Commit(Log) == a_expected);  // 2 回目は何もしない
	}

	void ChangedAfterCheck()
	{
		printf("changed between the check and the write\n");
		Image    im(0);
		PatchSet set("test");
		Fill(set, im);
		CHECK(set.Prepare(Log));
		DWORD old;
		VirtualProtect(im.slot, 8, PAGE_READWRITE, &old);
		*im.slot = reinterpret_cast<std::uintptr_t>(&GetTickCount);
		// slot は、ほかの誰かのもの。自分の書いた call だけを戻し、slot には触らない。自分の分は全部戻ったので kNotApplied。
		CHECK(set.Commit(Log) == State::kNotApplied);
		CHECK(im.Call(1) == 2);
		CHECK(*im.slot == reinterpret_cast<std::uintptr_t>(&GetTickCount));
	}

	// 別のスレッドが実行し続けている間に、8 バイト境界をまたぐ call を書き換える。
	void Concurrent()
	{
		printf("concurrent execution\n");
		int bad = 0;
		for (int round = 0; round < 100; ++round) {
			Image             im(0);
			std::atomic<bool> stop{ false };
			std::atomic<int>  wrong{ 0 };
			std::atomic<int>  ready{ 0 };
			std::thread       t[4];
			for (auto& x : t) x = std::thread([&] {
				++ready;
				while (!stop) { const int r = im.Call(1); if (r != 2 && r != 102) ++wrong; }
			});
			while (ready < 4) SwitchToThread();
			PatchSet set("test");
			set.AddCall("call", im.site, im.target, &Hook0, &g_original[0]);
			const auto quiet = [](const char*, ...) {};
			if (!set.Prepare(quiet) || set.Commit(quiet) != State::kApplied || im.Call(1) != 102) ++bad;
			stop = true;
			for (auto& x : t) x.join();
			bad += wrong;
		}
		CHECK(bad == 0);
	}
}

int main()
{
	for (std::size_t a = 0; a < 8; ++a) Normal(a);
	UnknownTarget();
	Failure(0, false, State::kNotApplied);
	Failure(1, false, State::kNotApplied);
	Failure(1, true, State::kCorrupted);
	ChangedAfterCheck();
	Concurrent();
	printf(g_failed ? "FAILED: %d\n" : "PASS\n", g_failed);
	return g_failed ? 1 : 0;
}
