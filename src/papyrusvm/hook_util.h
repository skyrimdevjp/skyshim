#pragma once

#include "RE/Skyrim.h"
#include "REL/Relocation.h"
#include "SKSE/Trampoline.h"

namespace skyshim::papyrusvm
{
	SKSE::Trampoline& Trampoline();

	template <class T, std::size_t N = 5>
	void WriteThunkCall(std::uintptr_t a_site)
	{
		T::original = T::Trampoline().write_call<N>(a_site, T::Hook);
	}

	template <class T>
	struct ThunkHook
	{
		static inline decltype(&T::Hook) original{ nullptr };

		static SKSE::Trampoline& Trampoline() { return skyshim::papyrusvm::Trampoline(); }
	};
}