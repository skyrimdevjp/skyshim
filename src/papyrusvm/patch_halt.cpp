#include "papyrusvm.h"

#include "unrecoverable_state.h"

#include <Windows.h>
#include <intrin.h>

namespace skyshim::papyrusvm
{
	void HaltIfUnrecoverablePatchState(LogFn a_log) noexcept
	{
		if (!UnrecoverablePatchState()) {
			return;
		}
		try {
			if (a_log) {
				a_log("STOP: PAPYRUS_VM unrecoverable patch rollback — terminating process");
			}
		} catch (...) {
		}
		if (TerminateProcess(GetCurrentProcess(), 1) == FALSE) {
			ExitProcess(1);
			__fastfail(static_cast<unsigned int>(FAST_FAIL_FATAL_APP_EXIT));
		}
	}
} // namespace skyshim::papyrusvm