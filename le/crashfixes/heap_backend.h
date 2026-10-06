#pragma once
// 取り込んだ Crash Fixes の割り当ての差し替え(UseOSAllocators=1)が使う、割り当ての関数の切り替え(Hyperion Suite と同じ働き)。
// crashfixes.cpp は、元のソース(le/crashfixes/src)を取り込む前に、malloc / free / realloc / _aligned_malloc / _aligned_free /
// _aligned_realloc / _strdup をここの関数に置き換える(元のファイルは書き換えない)。
// 使う側(Windows の CRT、TBB、mimalloc)は、最初の割り当ての前に 1 回だけ決める。そのあとは変えない
// (別の側で取った領域を解放すると壊れるため)。
#include <cstddef>

namespace skyshim::le::heap
{
	enum class Backend : int
	{
		kCrt = 0,       // Windows の CRT(元の Crash Fixes と同じ)
		kTbb = 1,       // TBB の scalable_malloc(SSE Engine Fixes と同じ)
		kMimalloc = 2,  // mimalloc
	};

	// 使う側を決める。最初の割り当てのあとでは変えられない(偽を返す)。
	bool        SetBackend(Backend a_backend);
	Backend     GetBackend();
	const char* BackendName(Backend a_backend);
}

extern "C"
{
	void* skyshim_heap_malloc(std::size_t a_size);
	void  skyshim_heap_free(void* a_ptr);
	void* skyshim_heap_realloc(void* a_ptr, std::size_t a_size);
	void* skyshim_heap_aligned_malloc(std::size_t a_size, std::size_t a_align);
	void  skyshim_heap_aligned_free(void* a_ptr);
	void* skyshim_heap_aligned_realloc(void* a_ptr, std::size_t a_size, std::size_t a_align);
	char* skyshim_heap_strdup(const char* a_str);
}
