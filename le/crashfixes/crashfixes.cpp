// 取り込んだ Crash Fixes v12 の入口(元の main.cpp の代わり)。
//
// 元のプラグインとの違い:
//   - SKSE プラグインとしての公開関数(SKSEPlugin_Query、SKSEPlugin_Load)と DllMain は持たない。
//     DllMain で入れていた修正(PreApply の印があるもの)は Preload が、SKSEPlugin_Load で入れていた修正は Install が入れる。
//   - 設定ファイル Data\SKSE\Plugins\CrashFixPlugin.ini に無い項目は、配布物の CrashFixPlugin.ini(v12 Beta 4)の値を使う。
//     元のプラグインは、項目が無いと -1(無効)として扱うため、設定ファイルが無いと何もしなかった。
// 元のソース(le/crashfixes/src)は、1 つの翻訳単位に全部を取り込む作りなので、plugin.h はこのファイルだけで読み込む。
#undef UNICODE
#undef _UNICODE

// 元の main.cpp が SKSE の PluginAPI.h から得ていた型の名前(SKSE の common/ITypes.h と同じ)。
typedef unsigned char      UInt8;
typedef unsigned short     UInt16;
typedef unsigned long      UInt32;
typedef unsigned long long UInt64;
typedef signed char        SInt8;
typedef signed short       SInt16;
typedef signed long        SInt32;
typedef signed long long   SInt64;

// 割り当ての関数の切り替え(Hyperion Suite と同じ働き。heap_backend.h)。元のソースが使う標準のヘッダーを先に読み込んでから、
// 元のソースの中の malloc などの呼び出しだけを、切り替えの関数に置き換える(標準のヘッダーの宣言は置き換えない)。
#include <Windows.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <chrono>
#include <fstream>
#include <list>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "heap_backend.h"
#define malloc           skyshim_heap_malloc
#define free             skyshim_heap_free
#define realloc          skyshim_heap_realloc
#define _aligned_malloc  skyshim_heap_aligned_malloc
#define _aligned_free    skyshim_heap_aligned_free
#define _aligned_realloc skyshim_heap_aligned_realloc
#define _strdup          skyshim_heap_strdup

#include "src/plugin.h"

#undef malloc
#undef free
#undef realloc
#undef _aligned_malloc
#undef _aligned_free
#undef _aligned_realloc
#undef _strdup

#include "crashfixes.h"

#include <climits>
#include <cstring>

int KnownCrash = 0;
int DoAllocatorBenchmark = 0;

void DebugUpdate()
{
#ifdef PROFILING_ENABLED
	profile::frame();
#endif

	if (DoAllocatorBenchmark > 0)
	{
		DoAllocatorBenchmark--;
		if (DoAllocatorBenchmark == 0)
			_DoActualBenchmark();
	}

	if (ListenMemBlockInfo && CustomBlocksEnabled)
	{
		for (int i = 8; i <= MAX_MEMORYBLOCK_OBJECT_SIZE; i += 4)
		{
			MemoryBlock * mb = CustomBlocks[i >> 2];
			if (!mb || mb->MaxFull >= 100.0f)
				continue;

			float full = mb->GetFullPercent();
			if (full > mb->MaxFull)
				mb->MaxFull = full;
		}
	}
}

namespace
{
	const char* const kIniPath = "./Data/SKSE/Plugins/CrashFixPlugin.ini";

	// 配布物の CrashFixPlugin.ini(v12 Beta 4)の値。設定ファイルに無い項目に使う。
	struct DefaultValue
	{
		const char* name;
		int         value;
	};
	const DefaultValue kDefaults[] = {
		{ "UseOSAllocators", 0 }, { "RecordCrashInfo", 0 }, { "LogMessageToFile", 1 }, { "WarnBadENB", 1 }, { "AlignHeapAllocate", 0 },
		{ "StrCmp", 1 }, { "StrLen", 1 }, { "UnkUniqueId", 1 }, { "Render650", 1 }, { "UnkObjRef4D4EB0", 1 }, { "NullSeenData", 1 },
		{ "StringRefSetNull", 1 }, { "SkipStrLenCrash", 1 }, { "bhvGraphUpdateLoad", 1 }, { "Unk11", 1 }, { "MissingNode", 1 },
		{ "IndexError1", 1 }, { "MovementPlannerAgentWarp", 1 }, { "UnallocatedMovaps", 1 }, { "CellNullCrash", 1 },
		{ "GetMainMagicEffect", 1 }, { "MountNodeCrash", 0 }, { "MountNodeWarn", 1 }, { "IKCrashWarn", 1 }, { "RenderSave", 1 },
		{ "MoveControllerCast", 1 }, { "SaveRenderCrash", 1 }, { "NullLoadedNodeIgnore", 0 }, { "NullLoadedNodeNotify", 1 },
		{ "NullActorBaseForm", 1 }, { "AVSetCrash", 1 }, { "StringCount32", 1 }, { "WarnSKSEMemoryPatch", 1 },
		{ "FixMovApsManuallyIfAlignedAllocateIsDisabled", 1 }, { "OverwriteArrayAllocator", 0 }, { "NullPlayerNode", 1 },
		{ "NullBaseFormMove", 1 }, { "NullRefNode", 1 }, { "NullOutfitEntry", 1 }, { "ActorDeleteNullBase", 1 }, { "DebugStream", 1 },
		{ "WarnTextureFailure", 1 }, { "NullParentNode", 1 }, { "RunAllocatorBenchmark", 0 }, { "CountAllocatorBenchmark", 1000000 },
		{ "TimesAllocatorBenchmark", 2 }, { "ThreadsAllocatorBenchmark", 1 }, { "CustomMemoryBlock", 0 },
		{ "CustomMemoryBlockTotalSizeMb", 64 }, { "MemoryInfoConsole", 1 }, { "EnderalSpecific", 1 }, { "FixUnsafeEffectList", 1 },
		{ "WarnNullCombatStyle", 1 }, { "HighFrequencyOSTimer", 0 }, { "HighFrequencyGameTimer", 0 },
	};

	// 元の main.cpp の多重読み込みの検出。ゲームの使われていない 1 バイト(0x0112C46E)に印を書く。
	// 外部の CrashFixPlugin.dll が別に読み込まれても、同じ印で二重の適用を防げる(後から来た方が「2 回読み込まれた」と表示して止まる)。
	const int  kUnusedByte = 0x112C46E;
	int        g_disableMe = 0;
	bool       g_preApplied = false;
	bool       g_installed = false;

	bool IsDisabled()
	{
		if (g_disableMe > 0) return true;
		if (g_disableMe == 0) {
			char mark = 0;
			ReadMemory(kUnusedByte, &mark, 1);
			if (mark != 0) {
				g_disableMe = 1;
				ShowMessageBoxN("Trying to load CrashFixPlugin.dll more than once! Is this file in multiple locations?");
				return true;
			}
			g_disableMe = -1;
			mark = 1;
			WriteMemory(kUnusedByte, &mark, 1);
		}
		return false;
	}
}

std::map<std::string, int> _g_overwrite;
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

namespace skyshim::le::crashfixes
{
	bool Preload(LogFn a_log)
	{
		if (g_preApplied) return true;
		if (IsDisabled()) {
			a_log("CRASH_FIXES=off (CrashFixPlugin.dll was already applied)");
			return false;
		}
		g_preApplied = true;

		// 割り当ての関数の切り替え(Hyperion Suite と同じ働き)。CrashFixPlugin.ini の [Patch] の Allocator(Skyshim の追加の項目)か、
		// 環境変数 SKYSHIM_ALLOCATOR で選ぶ。0 = Windows の CRT(元の Crash Fixes と同じ)、1 = TBB、2 = mimalloc。
		// 1 か 2 のときは、ゲームのヒープを差し替える UseOSAllocators も有効にする(差し替えが無いと、ゲームの割り当ては変わらない)。
		{
			int  choice = static_cast<int>(GetPrivateProfileIntA("Patch", "Allocator", 0, kIniPath));
			char env[16]{};
			if (GetEnvironmentVariableA("SKYSHIM_ALLOCATOR", env, sizeof(env)) > 0) choice = atoi(env);
			if (choice < 0 || choice > 2) choice = 0;
			const auto backend = static_cast<skyshim::le::heap::Backend>(choice);
			const bool set = skyshim::le::heap::SetBackend(backend);
			if (choice != 0 && set && ini::Get("UseOSAllocators", 0) <= 0) ini::Set("UseOSAllocators", 1);
			a_log("HEAP_ALLOCATOR=%s (Allocator=%d%s, UseOSAllocators=%d)", skyshim::le::heap::BackendName(skyshim::le::heap::GetBackend()), choice,
				set ? "" : ", NOT applied: memory was already allocated", ini::Get("UseOSAllocators", 0));
		}

		// 元の DllMain と同じ。ゲームの初期化が済んでいたら(フォームのヒープの初期化の印 0x01B418B0)、PreApply の修正は入れずに知らせる。
		const bool didInit = *reinterpret_cast<char*>(0x1B418B0) != 0;
		bool       didError = false;
		std::string applied;
		for (int i = 0;; i++) {
			PatchInfo* inf = plugin::GetInfo(i);
			if (!inf) break;
			if (!inf->PreApply) continue;
			const bool result = inf->Do(didInit);
			if (didInit && result) {
				if (!didError) {
					didError = true;
					ShowMessageBox("Error: \"%s\" option could not be applied because the game has already initialized!", inf->Name);
				}
				ini::Set(inf->Name, 0);
			} else if (result) {
				applied += applied.empty() ? "" : " ";
				applied += inf->Name;
			}
		}
		a_log("CRASH_FIXES_PRELOAD=%s (game initialized=%d) applied: %s", didInit ? "FAIL" : "PASS", didInit ? 1 : 0, applied.empty() ? "(none)" : applied.c_str());
		return true;
	}

	void Install(LogFn a_log)
	{
		if (!g_preApplied || g_installed) return;
		g_installed = true;

		std::string applied;
		int         count = 0;
		for (int i = 0;; i++) {
			PatchInfo* inf = plugin::GetInfo(i);
			if (!inf) break;
			if (inf->PreApply) continue;
			if (inf->Do(false)) {
				applied += applied.empty() ? "" : " ";
				applied += inf->Name;
				++count;
			}
		}
		a_log("CRASH_FIXES=PASS (%d options) applied: %s", count, applied.empty() ? "(none)" : applied.c_str());
	}
}
