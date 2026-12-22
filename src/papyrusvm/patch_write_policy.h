#pragma once

#include "patch_memory_win.h"

namespace skyshim::papyrusvm::patchwrite
{
	inline void ApplyOutcome(const patchmemory::WriteOutcome& a_out, patchmemory::WriteIntent a_intent, bool& a_unrecoverable,
		bool& a_installFailed)
	{
		if (a_out.ok) {
			return;
		}
		switch (a_out.failure) {
		case patchmemory::WriteFailure::ProtectRestore:
		case patchmemory::WriteFailure::ProtectVerify:
			a_unrecoverable = true;
			break;
		case patchmemory::WriteFailure::None:
			break;
		default:
			if (a_intent == patchmemory::WriteIntent::Rollback) {
				a_unrecoverable = true;
			} else {
				a_installFailed = true;
			}
			break;
		}
	}
}