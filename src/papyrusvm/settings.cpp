#include "RE/Skyrim.h"

#include "settings.h"

namespace skyshim::papyrusvm
{
	namespace
	{
		void LogIni(LogFn a_log, const char* a_msg)
		{
			if (a_log) a_log("PAPYRUS_VM ini: %s", a_msg);
		}

		void GetIniBool(CSimpleIniA& a_ini, bool& a_value, const char* a_section, const char* a_key, const char* a_comment, LogFn /*a_log*/)
		{
			a_value = a_ini.GetBoolValue(a_section, a_key, a_value);
			a_ini.SetBoolValue(a_section, a_key, a_value, a_comment);
		}

		bool GetIniIntClamped(CSimpleIniA& a_ini, int& a_value, int a_min, int a_max, const char* a_section, const char* a_key,
			const char* a_comment, LogFn a_log)
		{
			const long raw = a_ini.GetLongValue(a_section, a_key, a_value);
			if (raw < a_min || raw > a_max) {
				LogIni(a_log, "integer out of range; clamping");
				a_value = static_cast<int>(raw < a_min ? a_min : a_max);
			} else {
				a_value = static_cast<int>(raw);
			}
			a_ini.SetLongValue(a_section, a_key, a_value, a_comment);
			return true;
		}

		bool GetIniUIntClamped(CSimpleIniA& a_ini, std::uint32_t& a_value, std::uint32_t a_min, std::uint32_t a_max, const char* a_section,
			const char* a_key, const char* a_comment, LogFn a_log)
		{
			const long raw = a_ini.GetLongValue(a_section, a_key, static_cast<long>(a_value));
			if (raw < 0) {
				LogIni(a_log, "unsigned setting was negative; using 0");
				a_value = 0;
			} else if (static_cast<unsigned long>(raw) < a_min || static_cast<unsigned long>(raw) > a_max) {
				LogIni(a_log, "unsigned setting out of range; clamping");
				const auto clamped = raw < static_cast<long>(a_min) ? a_min : static_cast<std::uint32_t>(raw > static_cast<long>(a_max) ? a_max : raw);
				a_value = clamped;
			} else {
				a_value = static_cast<std::uint32_t>(raw);
			}
			a_ini.SetLongValue(a_section, a_key, static_cast<long>(a_value), a_comment);
			return true;
		}
	}

	Settings& Settings::Get()
	{
		static Settings s;
		return s;
	}

	void Settings::Load(LogFn a_log)
	{
		constexpr auto path = L"Data/SKSE/Plugins/SkyshimPapyrus.ini";

		CSimpleIniA ini;
		ini.SetUnicode();
		const auto rc = ini.LoadFile(path);
		iniLoadOk = (rc == SI_OK || rc == SI_UPDATED);
		if (!iniLoadOk) {
			LogIni(a_log, "LoadFile failed; defaults kept");
		}

		const char* vm = "VM";
		GetIniUIntClamped(ini, maxOpsPerFrame, 0, 2000, vm, "iMaxOpsPerFrame",
			"; Max Papyrus opcodes per frame (vanilla 100). 0 disables. Active range 100-2000 when enabled.", a_log);
		GetIniIntClamped(ini, stackDumpTimeoutMs, -1, 50'000'000, vm, "iStackDumpTimeoutMS",
			"; Milliseconds before VM stack dump (vanilla 5000). -1 vanilla; 0 disables patch; 1-50000000 when enabled.", a_log);

		const char* fixes = "Fixes";
		GetIniBool(ini, fixToggleScriptsSave, fixes, "bFixToggleScriptsCommand",
			"; ToggleScripts save/stack (unverified; ini true is ignored until kVerifiedToggleScriptsPatch).", a_log);
		GetIniBool(ini, fixRecursionOverflow, fixes, "bFixRecursionOverflow",
			"; Recursion mitigation (unverified; ini true is ignored until kVerifiedRecursionPatch).", a_log);

		if (fixToggleScriptsSave && !kVerifiedToggleScriptsPatch) {
			fixToggleScriptsSave = false;
			LogIni(a_log, "bFixToggleScriptsCommand=true ignored (patch not verified)");
			ini.SetBoolValue(fixes, "bFixToggleScriptsCommand", false, nullptr);
		}
		if (fixRecursionOverflow && !kVerifiedRecursionPatch) {
			fixRecursionOverflow = false;
			LogIni(a_log, "bFixRecursionOverflow=true ignored (patch not verified)");
			ini.SetBoolValue(fixes, "bFixRecursionOverflow", false, nullptr);
		}

		if (ini.SaveFile(path) < 0) {
			LogIni(a_log, "SaveFile failed");
		}
	}
}