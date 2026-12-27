// src/renderperf/pass_scope.h の確認(ゲーム無し)。戻り値 0 が合格。
#include "renderperf/pass_scope.h"

#include <cstdio>
#include <new>

using skyshim::renderperf::PassInfo;
using skyshim::renderperf::PassScope;

int main()
{
	int failed = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++failed; } } while (0)
	PassScope::Slot slot;
	int             a = 0, b = 0;
	const auto      current = [&](std::uint64_t f) { return PassScope::Current(slot, f); };
	CHECK(!current(1));
	{
		PassScope outer(slot, 1, { &a, 1 });
		CHECK(current(1) && current(1)->camera == &a && current(1)->cascade == 1);
		{
			PassScope inner(slot, 1, { &b, 2 });
			CHECK(!current(1));
			{
				PassScope third(slot, 1, { &b, 3 });
				CHECK(!current(1));
			}
			CHECK(!current(1));
		}
		CHECK(current(1) && current(1)->camera == &a && current(1)->cascade == 1);
		{
			PassScope again(slot, 1, { &b, 2 });
			CHECK(!current(1));
		}
		CHECK(current(1) && current(1)->camera == &a);
		CHECK(!current(2));  // フレームが変わったら使わない
	}
	CHECK(!current(1) && slot.depth == 0);
	{
		// 後片付けが走らないまま、次のフレームへ進んだとき。
		alignas(PassScope) unsigned char lost[sizeof(PassScope)];
		new (lost) PassScope(slot, 2, { &a, 1 });
		CHECK(current(2) && !current(3));
		PassScope next(slot, 3, { &b, 0 });
		CHECK(current(3) && current(3)->camera == &b);
	}
	CHECK(!current(3) && slot.depth == 0);
	printf(failed ? "FAILED: %d\n" : "PASS\n", failed);
	return failed ? 1 : 0;
}
