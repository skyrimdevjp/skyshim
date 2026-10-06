#ifndef _sk_memory_h
#define _sk_memory_h

#include "plugin.h"

void _debugMem(int * size, int * align, int * isalign)
{
	if (*size <= 0)
		return;

	if (*isalign != 0 && *align > 0 && (*align % 16) == 0)
		return;

	*align = 16;
	*isalign = 1;
}

void _debugMem2(int * ptr, int * isalign)
{
	if (*ptr == 0)
		return;

	if (*ptr == *((int*)0x1B418A0))
		return;

	if (*ptr == (*((int*)0x1B418A0) ^ 0x10))
		return;

	*isalign = 1;
}

void _doCF16()
{
	// Patch heap allocate to align memory 16.
	{
		static int _addr1 = 0xA48D60;
		static int _addr2 = 0xA48D68;
		{
			START_ASM1(CF16)
				START_ASM2(CF16)
				START_ASM3(CF16)

				mov edx, esp
				push ecx
				lea eax, [edx + 0xC]
				push eax
				lea eax, [edx + 8]
				push eax
				lea eax, [edx + 4]
				push eax
				call _debugMem
				add esp, 0xC
				pop ecx

				mov eax, 0x1BBEB54
				mov eax, [eax]
				sub esp, 0x14
				jmp _addr2

				END_ASM(CF16, _addr1, _addr2)
		};
	};

	// Patch heap free to align memory.
	{
		static int _addr1 = 0xA487B0;
		static int _addr2 = 0xA487B5;
		{
			START_ASM1(CF17)
				START_ASM2(CF17)
				START_ASM3(CF17)

				push esi
				lea eax, [esp+0xC]
				lea esi, [esp+0x8]
				pushad
				pushfd
				push eax
				push esi
				call _debugMem2
				add esp, 8
				popfd
				popad
				mov eax, [esp+8]

				jmp _addr2

				END_ASM(CF17, _addr1, _addr2)
		};
	};
}

void _doCF55()
{
	// Use movups instruction in locations that use movaps on memory that
	// isn't allocated with Skyrim's heap allocator, so it isn't guaranteed to be aligned.
	static int addr11[] = {
		0xDDB0B2,
		0xDDB0BC,
		0xDDB107,
		0xDDB110,
		0xDDB11B,

		0
	};
	static int addr10[] = {
		0xDDB0B9,
		0xDDB0C3,
		0xDDB0CE,
		0xDDB0D6,
		0xDDB0F7,
		0xDDB0FE,
		0xDDB114,

		0
	};

	// Instead of creating huge asm code just write instruction to memory directly.

	char data = (char)0x11;
	for (int i = 0; addr11[i] != 0; i++)
		WriteMemory(addr11[i] + 1, &data, 1);
	data = (char)0x10;
	for (int i = 0; addr10[i] != 0; i++)
		WriteMemory(addr10[i] + 1, &data, 1);
}

void _bad_Ret()
{
	ShowMessageBoxN("Skyrim has failed to allocate texture in memory! This could indicate running out of VRAM. Try using lower resolution textures.");

	Crash(2);
}

void _doCF91()
{
	{
		static int _addr1 = 0xC9170E;
		static int _addr2 = 0xC91714;
		START_ASM(CF91_0)

			test eax, eax
			jne CF91_0NZ
			pushad
			pushfd
			call _bad_Ret
			popfd
			popad

			CF91_0NZ:
		add esp, 0x18
			retn 0x30

			END_ASM(CF91_0, _addr1, _addr2)
	}
	{
		static int _addr1 = 0xC91724;
		static int _addr2 = 0xC9172A;
		START_ASM(CF91_1)

			test eax, eax
			jne CF91_1NZ
			pushad
			pushfd
			call _bad_Ret
			popfd
			popad

			CF91_1NZ :
		add esp, 0x18
			retn 0x30

			END_ASM(CF91_1, _addr1, _addr2)
	}
}

#endif
