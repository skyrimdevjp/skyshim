#include "patchset.h"

#include <Windows.h>

#include <cstdio>
#include <cstring>

namespace skyshim::hooks
{
	namespace
	{
		int  g_failWrite = -1;
		bool g_failRollback = false;
		int  g_writeIndex = 0;

		constexpr std::size_t kStubSize = 16;  // jmp [rip+2] + 詰め物 2 + 飛び先 8

		bool Readable(std::uintptr_t a_address, std::size_t a_size)
		{
			MEMORY_BASIC_INFORMATION mbi{};
			if (!VirtualQuery(reinterpret_cast<const void*>(a_address), &mbi, sizeof(mbi))) return false;
			if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
			return a_address + a_size <= reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
		}

		// call rel32 が届く範囲(±2 GB)に、実行できるページを確保する。プロセスの終わりまで解放しない。
		std::uint8_t* AllocateNear(std::uintptr_t a_address, std::size_t a_size)
		{
			SYSTEM_INFO si{};
			GetSystemInfo(&si);
			const std::uintptr_t step = si.dwAllocationGranularity;
			const std::uintptr_t base = a_address & ~(step - 1);
			constexpr std::uintptr_t range = 0x70000000;
			for (std::uintptr_t d = step; d < range; d += step) {
				for (const std::uintptr_t at : { base > d ? base - d : 0, base + d }) {
					if (!at) continue;
					MEMORY_BASIC_INFORMATION mbi{};
					if (!VirtualQuery(reinterpret_cast<const void*>(at), &mbi, sizeof(mbi)) || mbi.State != MEM_FREE) continue;
					if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), a_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return static_cast<std::uint8_t*>(p);
				}
			}
			return nullptr;
		}

		// 8 バイトの境界をまたぐ書き換えの間、ほかのスレッドを止める。止めている間は、ヒープもロックもログも使わない
		// (止めた相手がロックを持っていることがあるため)。だから、スレッドの列挙も、ヒープを使わない NtGetNextThread で行う。
		class FrozenThreads
		{
		public:
			~FrozenThreads() { Release(); }

			// 全部を止め、どのスレッドも (a_begin, a_end) の中を実行していなければ true。
			bool Freeze(std::uintptr_t a_begin, std::uintptr_t a_end)
			{
				using NtGetNextThread_t = LONG(NTAPI*)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE);
				static const auto next = reinterpret_cast<NtGetNextThread_t>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtGetNextThread"));
				if (!next) return false;
				const DWORD self = GetCurrentThreadId();
				// 止めている途中で新しいスレッドができることがあるので、新しく見つからなくなるまで繰り返す。
				for (bool found = true; found;) {
					found = false;
					HANDLE prev = nullptr;
					bool   closePrev = false;
					for (;;) {
						HANDLE     h = nullptr;
						const LONG status = next(GetCurrentProcess(), prev, THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION, 0, 0, &h);
						if (closePrev) CloseHandle(prev);
						if (status < 0) break;
						prev = h;
						closePrev = true;
						const DWORD id = GetThreadId(h);
						if (id == self || Known(id)) continue;
						if (_count == _threads.size()) { CloseHandle(h); return false; }
						if (SuspendThread(h) == static_cast<DWORD>(-1)) {
							if (WaitForSingleObject(h, 0) == WAIT_OBJECT_0) continue;
							DWORD code = 0;
							if (GetExitCodeThread(h, &code) && code != STILL_ACTIVE) continue;  // 終わったスレッド
							CloseHandle(h);
							return false;
						}
						_threads[_count] = h;
						_ids[_count++] = id;
						closePrev = false;  // ハンドルは Release が閉じる
						found = true;
						alignas(16) CONTEXT c{};
						c.ContextFlags = CONTEXT_CONTROL;
						// GetThreadContext は、止まり終わるまで待つ(SuspendThread だけでは、まだ動いていることがある)。
						if (!GetThreadContext(h, &c)) return false;
						if (c.Rip > a_begin && c.Rip < a_end) return false;
					}
				}
				return true;
			}

			void Release()
			{
				while (_count) {
					--_count;
					ResumeThread(_threads[_count]);
					CloseHandle(_threads[_count]);
				}
			}

		private:
			bool Known(DWORD a_id) const
			{
				for (std::size_t i = 0; i < _count; ++i) if (_ids[i] == a_id) return true;
				return false;
			}

			std::array<HANDLE, 512> _threads{};
			std::array<DWORD, 512>  _ids{};
			std::size_t             _count{ 0 };
		};

		// 書いて、読み返す。
		bool WriteVerified(std::uintptr_t a_address, const std::uint8_t* a_bytes, std::size_t a_size)
		{
			DWORD old = 0;
			auto* const p = reinterpret_cast<std::uint8_t*>(a_address);
			if (!VirtualProtect(p, a_size, PAGE_EXECUTE_READWRITE, &old)) return false;
			bool written = false;
			const std::uintptr_t word = a_address & ~std::uintptr_t{ 7 };
			if (a_address + a_size <= word + 8) {
				// 8 バイトの中に収まるので、1 回の書き込みで替わる。
				alignas(8) std::uint8_t merged[8];
				std::memcpy(merged, reinterpret_cast<const void*>(word), 8);
				std::memcpy(merged + (a_address - word), a_bytes, a_size);
				LONG64 value;
				std::memcpy(&value, merged, 8);
				InterlockedExchange64(reinterpret_cast<volatile LONG64*>(word), value);
				written = true;
			} else {
				for (int attempt = 0; attempt < 10 && !written; ++attempt) {
					FrozenThreads frozen;
					if (frozen.Freeze(a_address, a_address + a_size)) {
						std::memcpy(p, a_bytes, a_size);
						written = true;
					}
					frozen.Release();
					if (!written) Sleep(1);
				}
			}
			FlushInstructionCache(GetCurrentProcess(), p, a_size);
			DWORD ignored = 0;
			const bool protectedAgain = VirtualProtect(p, a_size, old, &ignored) != FALSE;
			return written && protectedAgain && std::memcmp(p, a_bytes, a_size) == 0;
		}
	}

	namespace test
	{
		void InjectWriteFailure(int a_nth, bool a_failRollback)
		{
			g_failWrite = a_nth;
			g_failRollback = a_failRollback;
			g_writeIndex = 0;
		}
	}

	void DescribeAddress(std::uintptr_t a_address, char* a_out, std::size_t a_size)
	{
		HMODULE module = nullptr;
		char    path[MAX_PATH]{};
		if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<const char*>(a_address), &module) &&
			GetModuleFileNameA(module, path, MAX_PATH)) {
			const char* name = std::strrchr(path, '\\');
			snprintf(a_out, a_size, "%s+0x%llX", name ? name + 1 : path, static_cast<unsigned long long>(a_address - reinterpret_cast<std::uintptr_t>(module)));
		} else {
			snprintf(a_out, a_size, "(no module) %p", reinterpret_cast<void*>(a_address));
		}
	}

	void PatchSet::Add(const Site& a_site)
	{
		if (_count == kMaxSites || _prepared || a_site.size > kMaxBytes) { _overflow = true; return; }
		_sites[_count++] = a_site;
	}

	void PatchSet::AddCall(const char* a_label, std::uintptr_t a_site, std::uintptr_t a_expected, const void* a_hook, std::uintptr_t* a_original)
	{
		Add({ .kind = Kind::kCall, .label = a_label, .address = a_site, .expected = a_expected, .hook = reinterpret_cast<std::uintptr_t>(a_hook), .original = a_original, .size = 5 });
	}

	void PatchSet::AddPointer(const char* a_label, std::uintptr_t a_slot, std::uintptr_t a_expected, const void* a_hook, std::uintptr_t* a_original)
	{
		Add({ .kind = Kind::kPointer, .label = a_label, .address = a_slot, .expected = a_expected, .hook = reinterpret_cast<std::uintptr_t>(a_hook), .original = a_original, .size = 8 });
	}

	void PatchSet::AddBytes(const char* a_label, std::uintptr_t a_site, const void* a_expected, const void* a_replacement, std::size_t a_size)
	{
		Site s{ .kind = Kind::kBytes, .label = a_label, .address = a_site, .size = a_size };
		if (a_size && a_size <= kMaxBytes) {
			std::memcpy(s.want.data(), a_expected, a_size);
			std::memcpy(s.after.data(), a_replacement, a_size);
		} else {
			_overflow = true;
		}
		Add(s);
	}

	void PatchSet::AddInlineCall(const char* a_label, std::uintptr_t a_site, const void* a_expected, std::size_t a_size, const void* a_hook)
	{
		Site s{ .kind = Kind::kInlineCall, .label = a_label, .address = a_site, .hook = reinterpret_cast<std::uintptr_t>(a_hook), .size = a_size };
		if (a_size >= 5 && a_size <= kMaxBytes) std::memcpy(s.want.data(), a_expected, a_size);
		else _overflow = true;
		Add(s);
	}

	void PatchSet::AddStub(const char* a_label, std::uintptr_t a_site, const void* a_expected, std::size_t a_size, const void* a_code, std::size_t a_codeSize)
	{
		Site s{ .kind = Kind::kStub, .label = a_label, .address = a_site, .size = a_size };
		const std::size_t aligned = (a_codeSize + 15) & ~std::size_t{ 15 };
		if (a_size < 5 || a_size > kMaxBytes || !a_codeSize || a_codeSize > kMaxCode || aligned > kMaxCode - _codeSize) { _overflow = true; return; }
		std::memcpy(s.want.data(), a_expected, a_size);
		std::memset(_code.data() + _codeSize, 0xCC, aligned);
		std::memcpy(_code.data() + _codeSize, a_code, a_codeSize);
		s.code = _codeSize;
		s.codeSize = aligned;
		_codeSize += aligned;
		Add(s);
	}

	bool PatchSet::Prepare(LogFn a_log)
	{
		if (_prepared || _overflow || !_count) { a_log("HOOKS %s=FAIL (bad patch list)", _name); return false; }
		bool        ok = true;
		std::size_t calls = 0;
		for (std::size_t i = 0; i < _count; ++i) {
			auto& s = _sites[i];
			if (!Readable(s.address, s.size)) { a_log("HOOKS %s %s=FAIL (address %p is not readable)", _name, s.label, reinterpret_cast<void*>(s.address)); ok = false; continue; }
			std::memcpy(s.before.data(), reinterpret_cast<const void*>(s.address), s.size);
			if (s.kind == Kind::kBytes || s.kind == Kind::kInlineCall || s.kind == Kind::kStub) {
				if (s.kind == Kind::kInlineCall) ++calls;
				if (std::memcmp(s.before.data(), s.want.data(), s.size) != 0) {
					a_log("HOOKS %s %s=FAIL (unexpected code at %p, first bytes %02X %02X %02X; not overwritten)", _name, s.label, reinterpret_cast<void*>(s.address), s.before[0], s.before[1], s.before[2]);
					ok = false;
				}
				continue;
			}
			std::uintptr_t target = 0;
			if (s.kind == Kind::kCall) {
				++calls;
				if (s.before[0] != 0xE8) { a_log("HOOKS %s %s=FAIL (byte %02X at %p, expected a call)", _name, s.label, s.before[0], reinterpret_cast<void*>(s.address)); ok = false; continue; }
				std::int32_t rel;
				std::memcpy(&rel, s.before.data() + 1, 4);
				target = s.address + 5 + static_cast<std::intptr_t>(rel);
			} else {
				if (s.address % 8) { a_log("HOOKS %s %s=FAIL (unaligned pointer)", _name, s.label); ok = false; continue; }
				std::memcpy(&target, s.before.data(), 8);
			}
			if (target != s.expected) {
				char who[MAX_PATH + 32];
				DescribeAddress(target, who, sizeof(who));
				a_log("HOOKS %s %s=FAIL (already redirected to %s; not overwritten)", _name, s.label, who);
				ok = false;
			}
		}
		if (!ok) return false;

		std::uint8_t*     stub = nullptr;
		const std::size_t memory = calls * kStubSize + _codeSize;
		if (memory) {
			// 同じ実行ファイルの中の場所だけを扱うので、最初の場所の近くに 1 つ確保すれば届く(届くかは、下で 1 つずつ確かめる)。
			std::uintptr_t first = 0;
			for (std::size_t i = 0; i < _count && !first; ++i) if (_sites[i].kind != Kind::kPointer && _sites[i].kind != Kind::kBytes) first = _sites[i].address;
			stub = AllocateNear(first, memory);
			if (!stub) { a_log("HOOKS %s=FAIL (no memory near the game image)", _name); return false; }
		}
		std::uint8_t* const stubs = stub;
		for (std::size_t i = 0; i < _count; ++i) {
			auto& s = _sites[i];
			if (s.kind == Kind::kCall || s.kind == Kind::kInlineCall) {
				constexpr std::uint8_t jmp[8] = { 0xFF, 0x25, 0x02, 0x00, 0x00, 0x00, 0xCC, 0xCC };
				std::memcpy(stub, jmp, 8);
				std::memcpy(stub + 8, &s.hook, 8);
				const auto rel = static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(stub)) - static_cast<std::int64_t>(s.address + 5);
				if (rel != static_cast<std::int32_t>(rel)) { a_log("HOOKS %s %s=FAIL (stub out of range)", _name, s.label); return false; }
				const auto rel32 = static_cast<std::int32_t>(rel);
				s.after[0] = 0xE8;
				std::memcpy(s.after.data() + 1, &rel32, 4);
				std::memset(s.after.data() + 5, 0x90, s.size - 5);
				stub += kStubSize;
			} else if (s.kind == Kind::kStub) {
				std::memcpy(stub, _code.data() + s.code, s.codeSize);
				const auto rel = static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(stub)) - static_cast<std::int64_t>(s.address + 5);
				if (rel != static_cast<std::int32_t>(rel)) { a_log("HOOKS %s %s=FAIL (stub out of range)", _name, s.label); return false; }
				const auto rel32 = static_cast<std::int32_t>(rel);
				s.after[0] = 0xE9;
				std::memcpy(s.after.data() + 1, &rel32, 4);
				std::memset(s.after.data() + 5, 0x90, s.size - 5);
				stub += s.codeSize;
			} else if (s.kind == Kind::kPointer) {
				std::memcpy(s.after.data(), &s.hook, 8);
			}
		}
		if (stubs) {
			DWORD old = 0;
			if (!VirtualProtect(stubs, memory, PAGE_EXECUTE_READ, &old)) { a_log("HOOKS %s=FAIL (cannot make the stubs executable)", _name); return false; }
			FlushInstructionCache(GetCurrentProcess(), stubs, memory);
		}
		_prepared = true;
		return true;
	}

	bool PatchSet::RollBack(std::size_t a_written, LogFn a_log)
	{
		bool ok = true;
		while (a_written) {
			const auto& s = _sites[--a_written];
			const auto* const now = reinterpret_cast<const void*>(s.address);
			if (std::memcmp(now, s.before.data(), s.size) == 0) continue;
			// 自分の書いたもの以外は戻さない(ほかの誰かが重ねている)。
			const bool restored = std::memcmp(now, s.after.data(), s.size) == 0 && !g_failRollback && WriteVerified(s.address, s.before.data(), s.size);
			if (!restored) { a_log("HOOKS %s %s=ROLLBACK FAILED at %p", _name, s.label, reinterpret_cast<void*>(s.address)); ok = false; }
		}
		return ok;
	}

	State PatchSet::Commit(LogFn a_log)
	{
		if (!_prepared || _state != State::kNotApplied) return _state;
		for (std::size_t i = 0; i < _count; ++i) {
			auto& s = _sites[i];
			if (s.original) *s.original = s.expected;  // 割り込みが呼ばれる前に、元の関数が分かるようにする
			// 検査のあとで、ほかの誰かが変えた場所には書かない。そこは自分のものではないので、戻す対象にも含めない。
			const bool unchanged = std::memcmp(reinterpret_cast<const void*>(s.address), s.before.data(), s.size) == 0;
			const bool injected = g_failWrite >= 0 && g_writeIndex++ == g_failWrite;
			if (!unchanged || injected || !WriteVerified(s.address, s.after.data(), s.size)) {
				a_log("HOOKS %s %s=FAIL (%s)", _name, s.label, unchanged ? "write failed" : "changed since the check");
				_state = RollBack(unchanged ? i + 1 : i, a_log) ? State::kNotApplied : State::kCorrupted;
				_prepared = false;  // 同じ組で、もう一度は試さない
				a_log("HOOKS %s=%s", _name, _state == State::kNotApplied ? "rolled back" : "CORRUPTED");
				return _state;
			}
		}
		_state = State::kApplied;
		a_log("HOOKS %s=PASS (%zu sites)", _name, _count);
		return _state;
	}

	bool PatchSet::StillOurs(LogFn a_log, std::size_t a_begin, std::size_t a_count) const
	{
		if (_state != State::kApplied) return false;
		bool ok = true;
		for (std::size_t i = a_begin; i < _count && i - a_begin < a_count; ++i) {
			const auto&  s = _sites[i];
			std::uint8_t now[kMaxBytes];
			std::memcpy(now, reinterpret_cast<const void*>(s.address), s.size);
			if (std::memcmp(now, s.after.data(), s.size) == 0) continue;
			std::uintptr_t target = 0;
			if (s.kind == Kind::kPointer) std::memcpy(&target, now, 8);
			else if ((now[0] == 0xE8 || now[0] == 0xE9) && s.size >= 5) { std::int32_t rel; std::memcpy(&rel, now + 1, 4); target = s.address + 5 + static_cast<std::intptr_t>(rel); }
			char who[MAX_PATH + 32];
			DescribeAddress(target, who, sizeof(who));
			a_log("HOOKS %s %s was changed by another module (now %s)", _name, s.label, who);
			ok = false;
		}
		return ok;
	}
}
