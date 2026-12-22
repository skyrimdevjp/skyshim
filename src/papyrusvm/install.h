#pragma once

namespace skyshim::papyrusvm
{
	using LogFn = void (*)(const char* fmt, ...);

	enum class PatchPhase
	{
		Validate,
		Prepare,
		Apply,
		Verify,
	};

	bool MaxOpsNeedsTrampoline();
	bool RunMaxOps(LogFn a_log, PatchPhase a_phase);
	bool RunStackDumpTimeout(LogFn a_log, PatchPhase a_phase);
	bool RunToggleScriptFix(LogFn a_log, PatchPhase a_phase);
	bool RunRecursionFix(LogFn a_log, PatchPhase a_phase);
}