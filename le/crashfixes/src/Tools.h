#ifndef _Tools_H
#define _Tools_H

#define START_ASM1(b) void * jumpAddress = NULL; _asm { mov jumpAddress, offset b##CodeStart
#define START_ASM2(b) jmp b##CodeEnd
#define START_ASM3(b) b##CodeStart:

#define START_ASM(b) void * jumpAddress = NULL; \
__asm { __asm mov jumpAddress, offset b##CodeStart \
__asm jmp b##CodeEnd \
__asm b##CodeStart: 

#define END_ASM(b, addr1, addr2) b##CodeEnd: \
} \
	WriteJump(addr1, addr2, (int)jumpAddress);

#define START_ASM_(b, addr1, addr2) { \
static int _addr1 = addr1; \
static int _addr2 = addr2; \
void * jumpAddress = NULL; \
__asm { __asm mov jumpAddress, offset b##CodeStart \
__asm jmp b##CodeEnd \
__asm b##CodeStart: 

#define END_ASM_(b) __asm b##CodeEnd: \
} \
WriteJump(_addr1, _addr2, (int)jumpAddress); \
}

bool WriteJump(int addressFrom1, int addressFrom2, int addressTo)
{
	DWORD oldProtect = 0;

	int len1 = addressFrom2 - addressFrom1;
	if (VirtualProtect((void *)addressFrom1, len1, PAGE_EXECUTE_READWRITE, &oldProtect))
	{
		*((unsigned char *)addressFrom1) = (unsigned char)0xE9;
		*((int *)(addressFrom1 + 1)) = (int)addressTo - addressFrom1 - 5;
		for (int i = 5; i < len1; i++)
			*((unsigned char *)(i + addressFrom1)) = (unsigned char)0x90;
		if (VirtualProtect((void *)addressFrom1, len1, oldProtect, &oldProtect))
			return true;
	}

	return false;
}

bool WriteMemory(int address, char * data, int length)
{
	DWORD oldProtect = 0;

	if (VirtualProtect((void *)address, length, PAGE_EXECUTE_READWRITE, &oldProtect))
	{
		memcpy((void*)address, data, length);
		if (VirtualProtect((void *)address, length, oldProtect, &oldProtect))
			return true;
	}

	return false;
}

bool ReadMemory(int address, char * data, int length)
{
	DWORD oldProtect = 0;

	if (VirtualProtect((void *)address, length, PAGE_EXECUTE_READWRITE, &oldProtect))
	{
		memcpy(data, (void*)address, length);
		if (VirtualProtect((void *)address, length, oldProtect, &oldProtect))
			return true;
	}

	return false;
}

#ifdef _CRASH_DEBUG

void WriteDebug(const char * fmt, ...)
{
	const char * FileName = "CrashFixPlugin.txt";

	std::ofstream file;
	file.open(FileName, std::ios::out | std::ios::app);

	if (!file.is_open())
		return;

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

	char writeBuf[512];

	va_list	argl;
	va_start(argl, fmt);
	vsprintf_s(writeBuf, sizeof(writeBuf), fmt, argl);
	file << writeBuf;
	va_end(argl);

	file << "\n";

	file.close();
}

void WriteDebug(std::string& str)
{
	const char * FileName = "CrashFixPlugin.txt";

	std::ofstream file;
	file.open(FileName, std::ios::out | std::ios::app);

	if (!file.is_open())
		return;

	file << str.c_str();

	file.close();
}

#endif

#endif
