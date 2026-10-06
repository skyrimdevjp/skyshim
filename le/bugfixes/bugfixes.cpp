// 取り込んだ Bug Fixes v1 の入口(元の main.cpp の代わり)。
//
// 元のプラグインとの違い:
//   - SKSE プラグインとしての公開関数は持たない。元の init_plugin(SKSEPlugin_Load から呼ばれる)と同じ処理を Install が行う。
//   - 設定ファイル Data\SKSE\Plugins\BugFixPlugin.ini に無い項目は、配布物の BugFixPlugin.ini(v1)の値を使う。
//     元のプラグインは、項目が無いと -1(無効)として扱うため、設定ファイルが無いと何もしなかった。
//   - 元のソースは、グローバルな名前(ini、WriteMemory など)を定義する。取り込んだ Crash Fixes も同じ名前を持つので、
//     元のヘッダーを名前空間 skyshim_le_bugfixes_src の中に読み込む(中身は書き換えていない)。
#undef UNICODE
#undef _UNICODE

#include <windows.h>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "bugfixes.h"

namespace skyshim_le_bugfixes_src
{
#include "src/plugin.h"

	std::map<std::string, int> _g_overwrite;
}

namespace
{
	const char* const kIniPath = "./Data/SKSE/Plugins/BugFixPlugin.ini";

	// 配布物の BugFixPlugin.ini(v1)の値。設定ファイルに無い項目に使う。
	struct DefaultValue
	{
		const char* name;
		int         value;
	};
	const DefaultValue kDefaults[] = {
		{ "FixPerkDoubleApply", 1 }, { "FixVerticalLookSensitivity", 1 }, { "FixLipSync", 1 }, { "FixSlowtimeCamera", 1 }, { "CapHavokFPS", 0 },
	};
}

namespace skyshim_le_bugfixes_src
{
	int ini::Get(const char * name, int missing)
	{
		if (!name || !*name)
			return missing;

		for (auto itr = _g_overwrite.begin(); itr != _g_overwrite.end(); itr++)
		{
			if (!strcmp(itr->first.c_str(), name))
				return itr->second;
		}

		// 設定ファイルの値。項目が無ければ、配布物の値。それも無ければ missing(元のプラグインと同じ)。
		constexpr int kAbsent = INT_MIN + 7;
		const int value = static_cast<int>(GetPrivateProfileIntA("Patch", name, kAbsent, kIniPath));
		if (value != kAbsent)
			return value;
		for (const auto& d : kDefaults)
		{
			if (!strcmp(d.name, name))
				return d.value;
		}
		return missing;
	}

	float ini::GetFloat(const char * name)
	{
		if (!name || !*name)
			return 0.0f;

		char floatBuf[64]{};
		GetPrivateProfileStringA("Patch", name, "", floatBuf, 32, kIniPath);

		if (strlen(floatBuf) > 0)
			return (float)atof(floatBuf);

		return 0.0f;
	}

	void ini::Set(const char * name, int value)
	{
		if (!name || !*name)
			return;

		_g_overwrite[name] = value;
	}
}

namespace skyshim::le::bugfixes
{
	void Install(void (*a_log)(const char*, ...))
	{
		namespace src = skyshim_le_bugfixes_src;
		std::string applied;
		for (int i = 0;; i++) {
			src::PatchInfo* inf = src::plugin::GetInfo(i);
			if (!inf) break;
			// 元の PatchInfo::Do は結果を返さないので、有効かどうかは同じ条件(項目の値が 1 以上)で記録する。
			if (src::ini::Get(inf->Name) > 0) {
				applied += applied.empty() ? "" : " ";
				applied += inf->Name;
			}
			inf->Do();
		}
		a_log("BUG_FIXES=PASS (built-in Bug Fixes v1) applied: %s", applied.empty() ? "(none)" : applied.c_str());
	}
}
