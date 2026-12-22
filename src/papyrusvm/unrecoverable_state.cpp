#include "unrecoverable_state.h"

namespace skyshim::papyrusvm
{
	namespace
	{
		bool g_unrecoverable{ false };
	}

	bool UnrecoverablePatchState() { return g_unrecoverable; }

	void SetUnrecoverablePatchState(bool a_value) { g_unrecoverable = a_value; }

	namespace test
	{
		void SetUnrecoverablePatchStateForHaltPath(bool a_value) { g_unrecoverable = a_value; }
	}
} // namespace skyshim::papyrusvm