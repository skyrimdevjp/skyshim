#include "RE/Skyrim.h"

#include "install.h"
#include "patch_report.h"
#include "settings.h"

namespace skyshim::papyrusvm
{
	bool RunToggleScriptFix(LogFn a_log, PatchPhase a_phase)
	{
		(void)a_log;
		if (a_phase != PatchPhase::Validate) return true;

		if (Settings::Get().fixToggleScriptsSave && Settings::kVerifiedToggleScriptsPatch) {
			RecordPatch("toggle_scripts", PatchOutcome::Failed, "verified path not implemented yet");
			return false;
		}

		RecordPatch("toggle_scripts", PatchOutcome::Disabled,
			Settings::kVerifiedToggleScriptsPatch ? "ini off" : "unverified (ini true ignored)");
		return true;
	}
}