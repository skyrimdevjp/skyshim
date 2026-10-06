#ifndef _sk_notfix_h
#define _sk_notfix_h

#include "plugin.h"

void _crashSkeleton()
{
	SetCrashed(3);
	ShowMessageBoxN("Skyrim has crashed due to a missing NiNode. This could indicate an incompatible skeleton, make sure you:\r\n1. Have XPMS skeleton installed.\r\n2. Don't have another skeleton overwrite XPMS in your mod manager.\r\n3. Have run FNIS.\r\n If this happened while you removed a clothing item it's definitely incompatible skeleton.");
}

void _crashMount()
{
	SetCrashed(4);
	ShowMessageBoxN("Skyrim has crashed because a non-humanoid NPC or an NPC with invalid skeleton tried to mount a horse. This is not supported and you most\r\nlikely have a mod that caused this to happen. It is recommended that you track it down and disable or fix the mod.");
}

void _crashIK()
{
	SetCrashed(5);
	ShowMessageBoxN("Skyrim has crashed while setting up FootIK. Some things you can try to fix this problem:\r\n1. Reduce the amount of installed animations.\r\n2. Try reload the save until it works.");
}

void _crashNullLoadedNode(int objRefPtr)
{
	int formId = 0;
	int baseId = 0;
	char formType = 0;
	if (objRefPtr)
	{
		formId = *((int*)(objRefPtr + 12));
		formType = *((char*)(objRefPtr + 18));
		int baseForm = *((int*)(objRefPtr + 36));
		if (baseForm)
		{
			baseId = *((int*)(baseForm + 12));
			formType = *((char*)(baseForm + 18));
		}
	}

	SetCrashed(6);
	ShowMessageBox("Skyrim has crashed because an object reference with form ID: 0x%X, base form ID: 0x%X and type: 0x%X failed to produce loaded node most likely due to corrupted mesh or other reasons.", formId, baseId, (int)formType);
}

void _warnMemory()
{
	static bool didWarn = false;

	if (didWarn)
		return;

	int formHeap = 0x1B418B0; // Static allocation.
	
	int defaultHeap = *((int*)(formHeap + 0x18));
	if (!defaultHeap)
		return;

	int maxSize = *((int*)(defaultHeap + 0x20));
	maxSize >>= 20;

	didWarn = true;

	if (maxSize > 256)
	{
		return;
	}
	else
	{
		static int _box = 0x8EE530;
		const char * msg = "Warning: SKSE memory fix is not active on your game! Make sure \"Data/SKSE/SKSE.ini\" has DefaultHeapInitialAllocMB=768 or higher under [Memory]. If using Mod Organizer try adding -forcesteamloader to SKSE startup options. You can diable this warning from \"Data/SKSE/Plugins/CrashFixPlugin.ini\" by setting \"WarnSKSEMemoryPatch\" to 0.";
		_asm
		{
			pushad
			pushfd

				lea eax, msg
				push eax
				push 0
				push 0
				push 0
				call _box
				add esp, 0x10

				popfd
				popad
		}
	}
}

void _doCF5()
{
	static int cf5_type = ini::Get("MissingNode");
	
	{
		static int _addr1 = 0x46ECF5;
		static int _addr2 = 0x46ECFB;
		static int _addr3 = 0x46EE9A;
		{
			START_ASM1(CF5)
				START_ASM2(CF5)
				START_ASM3(CF5)

				test esi, esi
				je CF5IsNull

				mov ebp, [esi + 0xB4]
				jmp _addr2

				CF5IsNull:
			cmp cf5_type, 1
				je CF5Normal
			add esp, 8
				jmp _addr3

				CF5Normal:
			call _crashSkeleton
				mov ebp, [esi + 0xB4] // this will crash
				jmp _addr2

				END_ASM(CF5, _addr1, _addr2)
		};
	};
}

void _doCF21()
{
	UInt32 data = 0;

	// Disable multithreaded movement.
	WriteMemory(0x12772AC, (char*)&data, 4);

	// Disable multithreaded face gen.
	WriteMemory(0x1240DDC, (char*)&data, 4);

	// Disable multithread bone update.
	WriteMemory(0x12CA46C, (char*)&data, 4);
}

void _doCF60()
{
	static int _addr1 = 0x6E7F85;
	static int _addr2 = 0x6E7F91;
	{
		START_ASM1(CF60)
			START_ASM2(CF60)
			START_ASM3(CF60)

			test eax, eax
			jne CF59Skip
			pushad
			pushfd
			call _crashMount
			popfd
			popad
		CF59Skip :
		mov ecx, [eax + 0x78]
			mov edx, [esi + 0x3C]
			add eax, 0x78
			mov eax, [eax + 4]
			jmp _addr2

			END_ASM(CF60, _addr1, _addr2)
	};
}

void _doCF61()
{
	static int _addr1 = 0xBFECC0;
	static int _addr2 = 0xBFECC5;
	{
		START_ASM1(CF61)
			START_ASM2(CF61)
			START_ASM3(CF61)

			cwde
			lea eax, [edx+eax*2]
			cmp eax, 0x10000
			jb CF61Warn
			movzx eax, word ptr[eax]
			jmp _addr2

		CF61Warn:
			pushad
				pushfd
				call _crashIK
				popfd
				popad
				movzx eax, word ptr[eax]
				jmp _addr2

			END_ASM(CF61, _addr1, _addr2)
	};
}

void _doCF66_0()
{
	static int _addr1 = 0x4C119E;
	static int _addr2 = 0x4C11A5;
	{
		START_ASM1(CF66_0)
			START_ASM2(CF66_0)
			START_ASM3(CF66_0)

			test eax, eax
			je CF66Skip
			mov edx, [eax]
			mov ecx, eax
			mov eax, [edx + 0x14]
			jmp _addr2
		CF66Skip :
		mov eax, [esp+4]
			push eax
			call _crashNullLoadedNode
			add esp, 4
			xor eax, eax
			mov edx, [eax] // <- crash
			mov ecx, eax
			mov eax, [edx+0x14]
			jmp _addr2

			END_ASM(CF66_0, _addr1, _addr2)
	};
}

void _doCF77()
{
	// New game.
	{
		static int _addr1 = 0x8773FB;
		static int _addr2 = 0x877400;

		{
			START_ASM1(CF77_0)
				START_ASM2(CF77_0)
				START_ASM3(CF77_0)

				pushad
				pushfd
				call _warnMemory
				popfd
				popad

				mov [esp+0x12], cx
				jmp _addr2

				END_ASM(CF77_0, _addr1, _addr2)
		};
	};

	// Continue.
	{
		static int _addr1 = 0x876BF0;
		static int _addr2 = 0x876BF7;

		{
			START_ASM1(CF77_1)
				START_ASM2(CF77_1)
				START_ASM3(CF77_1)

				pushad
				pushfd
				call _warnMemory
				popfd
				popad

				mov eax, 0x1B3FC98
				mov eax, [eax]
				cmp eax, 0
				jmp _addr2

				END_ASM(CF77_1, _addr1, _addr2)
		};
	};

	// Load.
	{
		static int _addr1 = 0x87707B;
		static int _addr2 = 0x877081;

		{
			START_ASM1(CF77_2)
				START_ASM2(CF77_2)
				START_ASM3(CF77_2)

				pushad
				pushfd
				call _warnMemory
				popfd
				popad

				mov ecx, [eax+0x18]
				mov eax, [ecx+0x1C]
				jmp _addr2

				END_ASM(CF77_2, _addr1, _addr2)
		};
	};
}

/*void _doCF78()
{
	static int _addr1 = 0x6BAC9A;
	static int _addr2 = 0x6BACA0;
	{
		START_ASM1(CF78)
			START_ASM2(CF78)
			START_ASM3(CF78)

			test eax, eax
			je CF78Is
			mov ecx, [eax+0x24]
			shr ecx, 5
			jmp _addr2

			CF78Is:
		pushad
			pushfd
			push esi
			call _crashNullActorBase
			add esp, 4
			popfd
			popad
			mov ecx, [eax + 0x24]
			shr ecx, 5
			jmp _addr2

			END_ASM(CF78, _addr1, _addr2)
	};
}*/

struct file_history
{
	file_history(const char * name)
	{
		Name = name ? _strdup(name) : NULL;
		Time = GetTickCount64();
	}

	~file_history()
	{
		if (Name)
			free(Name);
	}

	char * Name;
	UInt64 Time;
};

std::list<file_history*> _g_opened_file;
std::recursive_mutex f_mtx;

#define MAX_LIST_HISTORY 8

void _add_open_file(int hFile, const char * fileName)
{
	if (hFile == -1)
		return;

	f_mtx.lock();

	_g_opened_file.push_back(new file_history(fileName));
	if (_g_opened_file.size() > MAX_LIST_HISTORY)
	{
		auto itr = _g_opened_file.begin();
		file_history * b = *itr;
		_g_opened_file.erase(itr);

		delete b;
	}

	f_mtx.unlock();
}

void _hook_open()
{
	{
		static int _addr1 = 0xA58898;
		static int _addr2 = 0xA5889D;
		static int _addrf = 0xA58490;

		START_ASM(OFI1)

			call _addrf

			mov ecx, [esp + 8]

			pushad
			pushfd

			push ecx
			mov eax, [esi + 4]
			push eax
			call _add_open_file
			add esp, 8

			popfd
			popad

			jmp _addr2

			END_ASM(OFI1, _addr1, _addr2)
	}
}

/*void _hook_close()
{
{
static int _addr1 = 0xA58800;
static int _addr2 = 0xA58805;
static int _addrj = 0xA58300;

START_ASM(OFI2)

mov eax, [ecx+4]

pushad
pushfd
push eax
call _rem_open_file
add esp, 4
popfd
popad
jmp _addrj

END_ASM(OFI2, _addr1, _addr2)
}
}*/

void _cr_file_msg(std::string& str)
{
	UInt64 time = GetTickCount64();

	f_mtx.lock();

	char _time_buf[32];
	for (auto itr = _g_opened_file.rbegin(); itr != _g_opened_file.rend(); itr++)
	{
		UInt64 diff = time - (*itr)->Time;
		float diff_d = (float)((double)diff / 1000.0);
		if (diff_d < 1.0f)
			_snprintf_s(_time_buf, 32, "%f", diff_d);
		else if (diff_d < 2.0f)
			_snprintf_s(_time_buf, 32, "%.3f", diff_d);
		else if (diff_d < 4.0f)
			_snprintf_s(_time_buf, 32, "%.2f", diff_d);
		else if (diff_d < 10.0f)
			_snprintf_s(_time_buf, 32, "%.1f", diff_d);
		else
			_snprintf_s(_time_buf, 32, "%d", (int)diff_d);

		if (!str.empty())
			str = str + "\n\n";
		str = str + ((*itr)->Name ? (*itr)->Name : "") + "\" " + _time_buf + " seconds ago.";
	}

	f_mtx.unlock();
}

void _cr_ex()
{
	if (IsCrashed())
		return;

	UInt64 time = GetTickCount64();

	std::string str = "Game has crashed while reading binary data stream! This could indicate a corrupt NIF file. Here are the last opened files starting from most recent:";
	_cr_file_msg(str);

	SetCrashed(7);
	ShowMessageBoxN(str.c_str());
}

std::list<DWORD> _g_acThread;
std::recursive_mutex _g_acMutex;
int _g_acIgnore = 0;

void crashed_other(int espPtr)
{
	DWORD threadId = GetCurrentThreadId();
	_g_acMutex.lock();
	for (auto th : _g_acThread)
	{
		if (th == threadId)
		{
			threadId = 0;
			break;
		}
	}
	_g_acMutex.unlock();

	if (threadId == 0)
	{
		_cr_ex();
		Crash(9);
	}
	else
	{
		std::string stack = get_stack_string(espPtr);
		stack = "Game has crashed while setting string (this could still be corrupt NIF crash), stack: " + stack;
		_cr_file_msg(stack);
		ShowMessageBoxN(stack.c_str());
		Crash(15);
	}
}

#pragma optimize("", off)
void _try_other_stuff(int ediPtr, int espPtr)
{
	int temp = 0;
	__try
	{
		temp = *((int*)(ediPtr + 4));
	}
	__except (1)
	{
		crashed_other(espPtr);
	}
}
#pragma optimize("", on)

int _try_stuff(int ecx_ptr, int a2, int a3)
{
	DWORD threadId = GetCurrentThreadId();
	_g_acMutex.lock();
	_g_acThread.push_back(threadId);
	_g_acMutex.unlock();

	int result = 0;
	static int _addrf = 0xAFDF40;
	_asm
	{
		pushad
		pushfd

			mov ecx, ecx_ptr
			push a3
			push a2
			call _addrf
			mov result, eax

			popfd
			popad
	}
	_g_acMutex.lock();
	for (auto itr = _g_acThread.begin(); itr != _g_acThread.end(); itr++)
	{
		if (*itr == threadId)
		{
			_g_acThread.erase(itr);
			break;
		}
	}
	_g_acMutex.unlock();
	return result;
}

void _doCF87()
{
	_hook_open();

	if (ini::Get("DebugStream") > 1)
		_g_acIgnore = 1;

	{
		static int _addr1 = 0xAF52B1;
		static int _addr2 = 0xAF52B6;

		START_ASM(DB2)

			push ecx
			call _try_stuff
			add esp, 0xC

			jmp _addr2

			END_ASM(DB2, _addr1, _addr2)
	}

	START_ASM_(CF87, 0xA50A3D, 0xA50A43)

		mov eax, esp
		pushad
		pushfd
		push eax
		push edi
		call _try_other_stuff
		add esp, 8
		popfd
		popad
		mov eax, [edi+4]
		add edi, 4
		jmp _addr2

		END_ASM_(CF87)
}

void _crashCombatStyle(int actorPtr)
{
	int refId = 0;
	int baseId = 0;

	__try
	{
		if (actorPtr)
		{
			refId = *((int*)(actorPtr + 0xC));
			int basePtr = *((int*)(actorPtr + 0x24));
			if (basePtr)
				baseId = *((int*)(basePtr + 0xC));
		}
	}
	__except (1)
	{

	}

	SetCrashed(11);
	ShowMessageBox("Game has crashed due to actor missing TESCombatStyle form. The actor reference ID was 0x%X and base ID was 0x%X.", refId, baseId);
}

void _doCF104()
{
	START_ASM_(CF104, 0x8368AA, 0x8368AF)

		mov eax, 0x6E1500
		call eax
		test eax, eax
		je CF104Zero
		jmp _addr2

		CF104Zero:
	pushad
		pushfd
	push esi
		call _crashCombatStyle
		add esp, 4
		popfd
		popad
		jmp _addr2

		END_ASM_(CF104)
}

int ReadENBBool(const char * section, const char * key, bool& hasEnb)
{
	static char buf[32];
	static char defaultBuf[32];
	defaultBuf[0] = '\0';

	if (GetPrivateProfileString(section, key, defaultBuf, buf, 32, "./enblocal.ini") != 0)
	{
		hasEnb = true;

		char * buf2 = buf;
		while (*buf2 == ' ')
			buf2++;
		while (true)
		{
			int len = strlen(buf2);
			if (len <= 0)
				return 0;

			if (buf2[len - 1] == ' ')
				buf2[len - 1] = '\0';
			else
				break;
		}

		if (_stricmp(buf2, "true") == 0 || _stricmp(buf2, "1") == 0)
			return 1;
		if (_stricmp(buf2, "false") == 0 || _stricmp(buf2, "0") == 0)
			return -1;
	}

	return 0;
}

void WarnBadENB()
{
	bool shouldHaveENB = ini::Get("UseOSAllocators", 0) > 0;
	bool hasENB = false;

	{
		int result = ReadENBBool("MEMORY", "ExpandSystemMemoryX64", hasENB);
		if (result > 0)
		{
			ShowMessageBoxN("WARNING: ExpandSystemMemoryX64 must be set false in enblocal.ini or you may experience additional crashes!");
			return;
		}
	}

	if(shouldHaveENB)
	{
		int result = ReadENBBool("MEMORY", "ReduceSystemMemoryUsage", hasENB);

		if (!hasENB)
		{
			//ShowMessageBoxN("WARNING: UseOSAllocators recommends to set ReduceSystemMemoryUsage=true in enblocal.ini, you don't seem to have ENB or ENBoost installed. You can disable this warning by setting WarnBadENB to 0 in CrashFixPlugin.ini");
			return;
		}

		if (result <= 0)
		{
			ShowMessageBoxN("WARNING: UseOSAllocators recommends to set ReduceSystemMemoryUsage=true in enblocal.ini. You can disable this warning by setting WarnBadENB to 0 in CrashFixPlugin.ini");
			return;
		}
	}
}

LPTOP_LEVEL_EXCEPTION_FILTER orig_filter = NULL;
const char * crashDirPath = "./Data/SKSE/Plugins/CrashLog";
bool ensure_path()
{
	if (!CreateDirectory("./Data/SKSE", NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
		return false;
	if (!CreateDirectory("./Data/SKSE/Plugins", NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
		return false;
	if (!CreateDirectory(crashDirPath, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
		return false;
	return true;
}
bool crashWriteTime = true;
bool ignoreKnownCrash = true;
bool crashAppend = false;
bool crashNoMsg = false;

bool ShouldIgnoreCrash(EXCEPTION_POINTERS * info)
{
	if (ignoreKnownCrash && KnownCrash != 0)
		return true;

	// Game always crash there on exit, no point to fix.
	return info->ContextRecord->Eip == 0x55E05F;
}

void try_write_crash_info(EXCEPTION_POINTERS * info)
{
	time_t rawtime;
	struct tm timeinfo;
	
	time(&rawtime);
	errno_t err = localtime_s(&timeinfo, &rawtime);

	static char fileNameBuf[MAX_PATH];
	static char fileTimeBuf[80];

	if (err == 0)
		strftime(fileTimeBuf, 80, "%Y_%m_%d_%H-%M-%S", &timeinfo);
	else
		_snprintf_s(fileTimeBuf, 80, "%d", 0);

	if (crashWriteTime)
		_snprintf_s(fileNameBuf, MAX_PATH, "%s/crash_%s.txt", crashDirPath, fileTimeBuf);
	else
		_snprintf_s(fileNameBuf, MAX_PATH, "%s/crash_last.txt", crashDirPath);

	std::ofstream file = !crashAppend ? std::ofstream(fileNameBuf) : std::ofstream(fileNameBuf, std::ios_base::app);
	if (!file.good())
	{
		ShowMessageBox("Failed to open file for writing: \"%s\"", fileNameBuf);
		return;
	}

	if (!crashWriteTime && crashAppend)
		file << "===================================\n";

	file << "Crash info:\n";
	file << fileTimeBuf << " - ";

	file << std::hex << std::uppercase;

	file << info->ContextRecord->Eip;
	file << ": ";

	file << "V(1); ";

	file << "EAX(" << info->ContextRecord->Eax << "); ";
	file << "EBX(" << info->ContextRecord->Ebx << "); ";
	file << "ECX(" << info->ContextRecord->Ecx << "); ";
	file << "EDX(" << info->ContextRecord->Edx << "); ";
	file << "ESI(" << info->ContextRecord->Esi << "); ";
	file << "EDI(" << info->ContextRecord->Edi << "); ";
	file << "EBP(" << info->ContextRecord->Ebp << "); ";
	file << "ESP(" << info->ContextRecord->Esp << "); ";

	std::string stackStr = get_stack_string(info->ContextRecord->Esp, NULL, false);
	file << "STACK(" << stackStr.c_str() << ");";

	file << "\n\nNot so useful info (don't post unless asked):\n";

	stackStr = get_stack_string(info->ContextRecord->Esp, NULL, true);
	file << "STACK_FULL(" << stackStr.c_str() << ");\n";

	file.close();

	_snprintf_s(fileNameBuf, MAX_PATH, "Game has crashed with exception address 0x%X!", info->ContextRecord->Eip);
	LogToFile(fileNameBuf);
}

LONG WINAPI ExceptionFilter(EXCEPTION_POINTERS * info)
{
	static bool didException = false;
	bool didIgnore = false;
	if (!didException)
	{
		didException = true;
		__try
		{
			if (!ShouldIgnoreCrash(info))
				try_write_crash_info(info);
			else
				didIgnore = true;
		}
		__except (1)
		{

		}
	}
	else
		didIgnore = true;

	if (orig_filter != NULL)
		/*return */orig_filter(info); // returning here will make skyrim say stopped responding on regular game exit.

	return !didIgnore && !crashNoMsg ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER;
}

LPTOP_LEVEL_EXCEPTION_FILTER WINAPI SetUnhandledExceptionFilter_Disable(__in LPTOP_LEVEL_EXCEPTION_FILTER lpTopLevelExceptionFilter)
{
	return NULL;
}

void RecordCrashInfo()
{
	if (!ensure_path())
	{
		ShowMessageBox("Failed to create directory: %s", crashDirPath);
		return;
	}

	int value = ini::Get("RecordCrashInfo");
	if ((value & 1) == 0)
		return;
	if ((value & 2) != 0)
		crashWriteTime = false;
	if ((value & 4) != 0)
		ignoreKnownCrash = false;
	if ((value & 8) != 0)
		crashAppend = true;
	if ((value & 16) != 0)
		crashNoMsg = true;

	orig_filter = SetUnhandledExceptionFilter(&ExceptionFilter);

	// Don't let game disable the exception filter.
	int disableGame = (int)&SetUnhandledExceptionFilter_Disable;
	WriteMemory(0x106B0A4, (char*)&disableGame, 4);
}

#endif
