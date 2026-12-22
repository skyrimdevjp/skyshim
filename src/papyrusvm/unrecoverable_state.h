#pragma once

namespace skyshim::papyrusvm
{
	bool UnrecoverablePatchState();
	void SetUnrecoverablePatchState(bool a_value);

	namespace test
	{
		void SetUnrecoverablePatchStateForHaltPath(bool a_value);
	}
} // namespace skyshim::papyrusvm