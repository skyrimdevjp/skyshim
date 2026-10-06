#pragma once
// Skyshim が書いたファイル(元のソースには含まれていなかった plugin_header.h の代わり)。
// 元の各ヘッダーが使う、割り込みのマクロ(START_ASM、END_ASM)と書き換えの関数だけを持つ。
// 書き方は、同じ作者の Crash Fixes v12 の Tools.h の START_ASM_ / END_ASM_ と同じ。
// Windows.h などは、このファイルを読み込む前に、名前空間の外で読み込んでおく(bugfixes.cpp)。

#define START_ASM(b, addr1, addr2) { \
static int _addr1 = addr1; \
static int _addr2 = addr2; \
void * jumpAddress = NULL; \
__asm { __asm mov jumpAddress, offset b##CodeStart \
__asm jmp b##CodeEnd \
__asm b##CodeStart:

#define END_ASM(b) __asm b##CodeEnd: \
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
