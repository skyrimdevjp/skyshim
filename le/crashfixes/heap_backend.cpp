// 割り当ての関数の切り替え(heap_backend.h)。
#include "heap_backend.h"

#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>

#include <mimalloc.h>
// TBB のヘッダーの自動のリンク(tbb12.lib など)を止める。使うのは tbbmalloc.lib だけで、CMakeLists.txt で指定する。
#define __TBB_NO_IMPLICIT_LINKAGE        1
#define __TBBMALLOC_NO_IMPLICIT_LINKAGE  1
#include <tbb/scalable_allocator.h>

namespace skyshim::le::heap
{
	namespace
	{
		std::atomic<int>  g_backend{ static_cast<int>(Backend::kCrt) };
		std::atomic<bool> g_locked{ false };  // 最初の割り当てで立てる
	}

	bool SetBackend(Backend a_backend)
	{
		if (g_locked.load()) return static_cast<int>(a_backend) == g_backend.load();
		g_backend.store(static_cast<int>(a_backend));
		return true;
	}

	Backend GetBackend() { return static_cast<Backend>(g_backend.load()); }

	const char* BackendName(Backend a_backend)
	{
		switch (a_backend) {
		case Backend::kTbb:      return "tbb";
		case Backend::kMimalloc: return "mimalloc";
		default:                 return "crt";
		}
	}

	namespace
	{
		Backend Use()
		{
			g_locked.store(true);
			return static_cast<Backend>(g_backend.load());
		}
	}
}

using skyshim::le::heap::Backend;

extern "C"
{
	void* skyshim_heap_malloc(std::size_t a_size)
	{
		switch (skyshim::le::heap::Use()) {
		case Backend::kTbb:      return scalable_malloc(a_size);
		case Backend::kMimalloc: return mi_malloc(a_size);
		default:                 return malloc(a_size);
		}
	}

	void skyshim_heap_free(void* a_ptr)
	{
		switch (skyshim::le::heap::Use()) {
		case Backend::kTbb:      scalable_free(a_ptr); break;
		case Backend::kMimalloc: mi_free(a_ptr); break;
		default:                 free(a_ptr); break;
		}
	}

	void* skyshim_heap_realloc(void* a_ptr, std::size_t a_size)
	{
		switch (skyshim::le::heap::Use()) {
		case Backend::kTbb:      return scalable_realloc(a_ptr, a_size);
		case Backend::kMimalloc: return mi_realloc(a_ptr, a_size);
		default:                 return realloc(a_ptr, a_size);
		}
	}

	void* skyshim_heap_aligned_malloc(std::size_t a_size, std::size_t a_align)
	{
		switch (skyshim::le::heap::Use()) {
		case Backend::kTbb:      return scalable_aligned_malloc(a_size, a_align);
		case Backend::kMimalloc: return mi_malloc_aligned(a_size, a_align);
		default:                 return _aligned_malloc(a_size, a_align);
		}
	}

	void skyshim_heap_aligned_free(void* a_ptr)
	{
		switch (skyshim::le::heap::Use()) {
		case Backend::kTbb:      scalable_aligned_free(a_ptr); break;
		case Backend::kMimalloc: mi_free(a_ptr); break;
		default:                 _aligned_free(a_ptr); break;
		}
	}

	void* skyshim_heap_aligned_realloc(void* a_ptr, std::size_t a_size, std::size_t a_align)
	{
		switch (skyshim::le::heap::Use()) {
		case Backend::kTbb:      return scalable_aligned_realloc(a_ptr, a_size, a_align);
		case Backend::kMimalloc: return mi_realloc_aligned(a_ptr, a_size, a_align);
		default:                 return _aligned_realloc(a_ptr, a_size, a_align);
		}
	}

	char* skyshim_heap_strdup(const char* a_str)
	{
		if (!a_str) return nullptr;
		const std::size_t n = strlen(a_str) + 1;
		auto*             p = static_cast<char*>(skyshim_heap_malloc(n));
		if (p) memcpy(p, a_str, n);
		return p;
	}
}
