#pragma once

namespace skyshim::papyrusvm
{
	using LogFn = void (*)(const char* fmt, ...);

	bool InstallMaxOps(LogFn a_log);
	bool InstallRecursionFix(LogFn a_log);
	bool InstallToggleScriptFix(LogFn a_log);
	bool InstallStackDumpTimeout(LogFn a_log);
}