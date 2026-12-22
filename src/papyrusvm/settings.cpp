#include "RE/Skyrim.h"

#include "settings.h"

#include <string>

namespace skyshim::papyrusvm
{
	namespace
	{
		void GetIniBool(CSimpleIniA& a_ini, bool& a_value, const char* a_section, const char* a_key, const char* a_comment)
		{
			a_value = a_ini.GetBoolValue(a_section, a_key, a_value);
			a_ini.SetBoolValue(a_section, a_key, a_value, a_comment);
		}

		void GetIniInt(CSimpleIniA& a_ini, int& a_value, const char* a_section, const char* a_key, const char* a_comment)
		{
			a_value = a_ini.GetLongValue(a_section, a_key, a_value);
			a_ini.SetLongValue(a_section, a_key, a_value, a_comment);
		}

		void GetIniUInt(CSimpleIniA& a_ini, std::uint32_t& a_value, const char* a_section, const char* a_key, const char* a_comment)
		{
			const long v = a_ini.GetLongValue(a_section, a_key, static_cast<long>(a_value));
			a_value = static_cast<std::uint32_t>(v);
			a_ini.SetLongValue(a_section, a_key, v, a_comment);
		}
	}

	Settings& Settings::Get()
	{
		static Settings s;
		return s;
	}

	void Settings::Load()
	{
		constexpr auto path = L"Data/SKSE/Plugins/SkyshimPapyrus.ini";

		CSimpleIniA ini;
		ini.SetUnicode();
		ini.LoadFile(path);

		const char* vm = "VM";
		GetIniUInt(ini, maxOpsPerFrame, vm, "iMaxOpsPerFrame",
			"; Max Papyrus opcodes per frame (vanilla 100). 0 disables. Active range 100-2000 (out of range is clamped).");
		GetIniInt(ini, stackDumpTimeoutMs, vm, "iStackDumpTimeoutMS",
			"; Milliseconds before VM stack dump when overstressed (vanilla 5000). -1 leaves vanilla; 0 disables the patch.");

		const char* fixes = "Fixes";
		GetIniBool(ini, fixToggleScriptsSave, fixes, "bFixToggleScriptsCommand",
			"; Keep ToggleScripts off/on across save and stack dump. Default off until save/load path is verified.");
		GetIniBool(ini, fixRecursionOverflow, fixes, "bFixRecursionOverflow",
			"; Mitigate runaway nested script calls (1000+ depth). Default off until ABI/runtime verification.");

		ini.SaveFile(path);
	}
}