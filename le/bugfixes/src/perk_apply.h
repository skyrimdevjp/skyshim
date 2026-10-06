#pragma once

unsigned int next_actor_clear = 0;

void asm_do_add(int actorPtr, int perkPtr, int a13)
{
	unsigned int val = 0;

	if (*((unsigned int*)(actorPtr + 0xC)) == next_actor_clear)
	{
		next_actor_clear = 0;
		if (*((unsigned int*)(actorPtr + 0xC)) != 0x14)
			val |= 0x100;
	}

	static int _func = 0x6A43E0;
	int taskPool = *((int*)0x1B38308);

	_asm
	{
		pushad
		pushfd

			push a13
			push val
			push perkPtr
			push actorPtr
			mov ecx, taskPool
			call _func

			popfd
			popad
	}
}

void asm_do_handle(int actorPtr, unsigned int val)
{
	bool shouldClear = (val & 0x100) != 0;

	if (shouldClear)
	{
		static int _addrf = 0x7262A0;
		int apm = *((int*)(actorPtr + 0x88));
		if (apm != 0)
		{
			_asm
			{
				pushad
				pushfd
					mov ecx, apm
					call _addrf
					popfd
					popad
			}
		}
	}
}

void FixPerkDoubleApply()
{
	START_ASM(BF1_1, 0x6A27D3, 0x6A27D8)

		mov edx, [esi + 0xC]
		push edx
		jmp _addr2

		END_ASM(BF1_1)

		START_ASM(BF1_2, 0x550973, 0x550984)

		mov eax, [esp + 0x10]
		push ebx
		mov ebx, [esp + 0xC + 0xC]
		push esi
		mov esi, ecx
		push edi
		mov edi, [esp + 0x18]

		pushad
		pushfd
		push eax
		push edi
		call asm_do_handle
		add esp, 8
		popfd
		popad

		jmp _addr2

		END_ASM(BF1_2)

		START_ASM(BF1_3, 0x6A440B, 0x6A4410)

		mov edx, [esp + 0x48 + 0xC]
		jmp _addr2

		END_ASM(BF1_3)

		START_ASM(BF1_4, 0x54F48E, 0x54F4A5)

		movzx edx, byte ptr[edx + 4]
		push edx
		push eax
		mov eax, [ecx + 4]
		push eax
		call asm_do_add
		add esp, 0xC

		jmp _addr2

		END_ASM(BF1_4)

		START_ASM(BF1_5, 0x7212A4, 0x7212AB)

		mov[esp + 4], ecx
		mov ecx, [ecx + 0xC]
		mov next_actor_clear, ecx
		lea ecx, [esp]

		jmp _addr2

		END_ASM(BF1_5)
}
