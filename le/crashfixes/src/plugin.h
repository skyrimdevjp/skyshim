#ifndef _sk_plugin_h
#define _sk_plugin_h

//#define _CRASH_DEBUG
//#define _STRING_DEBUG
//#define MY_DEBUG

//#define PROFILING_ENABLED

#include "Windows.h"

#include <list>
#include <mutex>
#include <stdio.h>
#include <stdlib.h>
#include <fstream>
#include <thread>
#include <map>
#include <unordered_map>
#include <sstream>

struct ini
{
	static int Get(const char * name, int missing = -1);
	static float GetFloat(const char * name);
	static void Set(const char * name, int value);
};

int __do_write(std::stringstream& ss, int addr, int * skip, bool full, bool& wrote)
{
	char buf[32];
	int failed = 0;

	__try
	{
		int val = *((int*)addr);
		if (full || val >= 0x400000 && val < 0x106A31A)
		{
			if (skip)
			{
				for (int i = 0; skip[i] != 0; i++)
				{
					if (val == skip[i])
					{
						failed = -1;
						break;
					}
				}
			}

			if (failed >= 0)
			{
				if(wrote)
					_snprintf_s(buf, 32, " %X", (unsigned int)val);
				else
					_snprintf_s(buf, 32, "%X", (unsigned int)val);
				ss << buf;
				wrote = true;
				failed = 1;
			}
		}
	}
	__except (1)
	{
		failed = -1;
	}
	return failed;
}

std::string get_stack_string(int address, int * skip = NULL, bool full = false)
{
	std::stringstream ss;

	int idx = 0;
	bool wrote = false;
	while (idx < 256)
	{
		int failed = __do_write(ss, address + 4 * idx, skip, full, wrote);
		
		if (failed < 0)
			break;

		if (failed > 0)
			skip = NULL;

		idx++;
	}

	return ss.str();
}

typedef void(__cdecl * GameError_Delegate)(const char * msg, const char * title, int flags);

extern int KnownCrash;

void LogToFile(const char * buf)
{
	static int _enabled = 0;
	if (_enabled == 0)
	{
		_enabled = ini::Get("LogMessageToFile");
		if (_enabled <= 0)
			_enabled = -1;
	}
	if (_enabled < 0)
		return;

	std::ofstream file = std::ofstream("Data\\SKSE\\Plugins\\CrashFixPluginLog.txt", std::ios_base::app);
	if (!file.good())
	{
		_enabled = -1;
		return;
	}

	{
		time_t rawtime;
		struct tm timeinfo;
		char buffer[80];

		time(&rawtime);
		errno_t err = localtime_s(&timeinfo, &rawtime);

		if (err == 0)
		{
			strftime(buffer, 80, "%d %b %H:%M:%S ", &timeinfo);
			file << buffer;
		}
	}

	file << buf;
	file << "\n\n";
	file.close();
}

void SetCrashed(int code)
{
	KnownCrash = code;
}

bool IsCrashed()
{
	return KnownCrash != 0;
}

void Crash(int code)
{
	SetCrashed(code);
	*((int*)0x1000 + code) = 5;
}

void PrintConsole(const char * fmt, ...)
{
	static char writeBuf[1000];
	static int printConsole = 0x8486F0;

	va_list	argl;
	va_start(argl, fmt);
	vsnprintf_s(writeBuf, sizeof(writeBuf), fmt, argl);
	va_end(argl);

	int consoleManager = *((int*)0x1B10B58);
	if (consoleManager == 0)
		return;

	std::string str = writeBuf;
	size_t pos = 0;
	while ((pos = str.find("%", pos)) != std::string::npos)
	{
		str.replace(pos, 1, "%%");
		pos += 2;
	}

	const char * msg = str.c_str();

	va_list args2;
	_asm
	{
		mov ecx, consoleManager
		mov eax, args2
			push eax
			mov eax, msg
			push eax
			call printConsole
	}
}

void ShowMessageBoxN(const char * msg)
{
	LogToFile(msg);

	GameError_Delegate func = (GameError_Delegate)0xF761DC;
	func(msg, "Message from Crash Fixes", 0x12010);
}

void ShowMessageBox(const char * fmt, ...)
{
	static char writeBuf[32768];

	va_list	argl;
	va_start(argl, fmt);
	vsprintf_s(writeBuf, sizeof(writeBuf), fmt, argl);
	va_end(argl);

	ShowMessageBoxN(writeBuf);
}

#ifdef _CRASH_DEBUG
#include <time.h>
#endif
#include "Tools.h"

extern void DebugUpdate();

void InstallUpdater()
{
	static bool _installed = false;
	if (_installed)
		return;

	_installed = true;

	static int _addr1 = 0x69470D;
	static int _addr2 = 0x694712;
	static int _addr3 = 0x691620;

	START_ASM1(DU1)
		START_ASM2(DU1)
		START_ASM3(DU1)

		call _addr3
		pushad
		pushfd
		call DebugUpdate
		popfd
		popad

		jmp _addr2

		END_ASM(DU1, _addr1, _addr2)
}

#include "profiling.h"
#include "hacks.h"
#include "notfix.h"
#include "threading.h"
#include "memory.h"
#include "block.h"
#include "allocator_custom.h"
#include "allocator.h"
#include "allocator_benchmark.h"
#include "string_save.h"
#include "debug.h"
#include "timer.h"

typedef void(*PatchDelegate)();

struct PatchInfo
{
	PatchInfo(PatchDelegate func, const char * name, const char * notName1 = NULL, const char * notName2 = NULL, const char * reqName1 = NULL, bool preApply = false)
	{
		Func = func;
		Name = name;
		NotName1 = notName1;
		NotName2 = notName2;
		ReqName1 = reqName1;
		PreApply = preApply;
	}

	PatchDelegate Func;
	const char * Name;
	const char * NotName1;
	const char * NotName2;
	const char * ReqName1;
	bool PreApply;

	bool Do(bool skip)
	{
		int missing = -1;

		int enabled = ini::Get(Name, missing);
		if (enabled <= 0)
			return false;

		if (NotName1 != NULL)
		{
			int enabled2 = ini::Get(NotName1);
			if (enabled2 > 0)
				return false;
		}

		if (NotName2 != NULL)
		{
			int enabled2 = ini::Get(NotName2);
			if (enabled2 > 0)
				return false;
		}

		if (ReqName1 != NULL)
		{
			int enabled2 = ini::Get(ReqName1);
			if (enabled2 <= 0)
				return false;
		}

		if (!skip && Func != NULL)
			Func();
		return true;
	}
};

struct plugin
{
	static PatchInfo * GetInfo(int index)
	{
		if (index < 0)
			return NULL;

		static PatchInfo patches[] = {
			PatchInfo(NULL, "LogMessageToFile"),
			PatchInfo(WarnBadENB, "WarnBadENB"),
			PatchInfo(RecordCrashInfo, "RecordCrashInfo"),
			PatchInfo(_doCF1, "StrCmp"),
			PatchInfo(_doCF1_0, "StrCmpNoTry", "StrCmp"),
			PatchInfo(_doCF2, "StrLen"),
			PatchInfo(_doCF3, "UnkUniqueId"),
			PatchInfo(_doCF4, "Render650"),
			PatchInfo(_doCF6, "UnkObjRef4D4EB0"),
			PatchInfo(_doCF7, "NullSeenData"),
			PatchInfo(_doCF8, "StringRefSetNull"),
			PatchInfo(_doCF9, "SkipStrLenCrash"),
			PatchInfo(_doCF10, "bhvGraphUpdateLoad"),
			PatchInfo(_doCF11, "Unk11"),
			PatchInfo(_doCF5, "MissingNode"),
			PatchInfo(_doCF16, "AlignHeapAllocate", "UseOSAllocators", "RunAllocatorBenchmark"),
			PatchInfo(_doCF21, "AutoDisableMTIni"),
			PatchInfo(_doCF30, "ShadowNode"), // _doCF24
			PatchInfo(_doCF29, "IndexError1"),
			PatchInfo(_doCF49, "MovementPlannerAgentWarp"),
			PatchInfo(_doCF55, "UnallocatedMovaps"),
			PatchInfo(_doCF57, "CellNullCrash"),
			PatchInfo(_doCF58, "GetMainMagicEffect"),
			PatchInfo(_doCF59, "MountNodeCrash"),
			PatchInfo(_doCF60, "MountNodeWarn", "MountNodeCrash"),
			PatchInfo(_doCF61, "IKCrashWarn"),
			PatchInfo(_doCF62, "RenderSave"),
			PatchInfo(_doCF63, "MoveControllerCast"),
			PatchInfo(_doCF64, "SaveRenderCrash"),
			PatchInfo(_doCF66, "NullLoadedNodeIgnore"),
			PatchInfo(_doCF66_0, "NullLoadedNodeNotify", "NullLoadedNodeIgnore"),
			PatchInfo(_doCF71, "NullActorBaseForm"),
			PatchInfo(_doCF72, "AVSetCrash"),
			PatchInfo(_doCF75, "StringCount32"),
			PatchInfo(_doCF77, "WarnSKSEMemoryPatch"),
			//PatchInfo(_doCF78, "ReportActorCrashFormId"),
			PatchInfo(_doCF79, "UseOSAllocators", "RunAllocatorBenchmark", NULL, NULL, true),
			PatchInfo(_doCF80, "FixMovApsManuallyIfAlignedAllocateIsDisabled", "AlignHeapAllocate"),
			PatchInfo(_doCF81, "OverwriteArrayAllocator", NULL, NULL, "UseOSAllocators", true),
			PatchInfo(_doCF82, "NullPlayerNode"),
			PatchInfo(_doCF83, "NullBaseFormMove"),
			PatchInfo(_doCF87, "DebugStream"),
			PatchInfo(_doCF84, "NullRefNode"),
			PatchInfo(_doCF85, "NullOutfitEntry"),
			PatchInfo(_doCF86, "ActorDeleteNullBase"),
			PatchInfo(_doCF91, "WarnTextureFailure"),
			PatchInfo(_doCF93, "NullParentNode"),
			PatchInfo(_customMemoryBlock, "CustomMemoryBlock", "RunAllocatorBenchmark", NULL, "UseOSAllocators", true),
			PatchInfo(_memBlockInfo, "MemoryInfoConsole", NULL, NULL, "CustomMemoryBlock"),
			PatchInfo(_doCF95, "EnderalSpecific"),
			PatchInfo(FixUnsafeEffectList, "FixUnsafeEffectList"),
			PatchInfo(HighFrequencyOSTimer, "HighFrequencyOSTimer", NULL, NULL, NULL, true),
			PatchInfo(HighFrequencyGameTimer, "HighFrequencyGameTimer"),
			PatchInfo(_doCF104, "WarnNullCombatStyle"),

			PatchInfo(_RunAllocatorBenchmark, "RunAllocatorBenchmark"),

#ifdef PROFILING_ENABLED
			PatchInfo(_enableProfiling, "EnableProfiling"),
#endif
			
			// End.
			PatchInfo(NULL, NULL)
		};

		int i = 0;
		while (patches[i].Name != NULL)
		{
			if (i == index)
				return &patches[i];

			i++;
		}

		return NULL;
	}
};

#endif
