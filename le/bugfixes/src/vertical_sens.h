#pragma once

void FixVerticalLookSensitivity()
{
	static int magic = 0x3CC0C0C0; // 1 / 42.5

	START_ASM(BF2_1, 0x8404A5, 0x8404B1) // Third person state (free look)

		mov[esp + 0x14], ecx
		lea ecx, magic
		fld dword ptr[ecx]
		mov ecx, 0x1B4ADE4
		fld dword ptr[ecx]
		jmp _addr2

		END_ASM(BF2_1)

		START_ASM(BF2_2, 0x838FD8, 0x838FE4) // Dragon camera state

		mov[esp + 0x14], ecx
		lea ecx, magic
		fld dword ptr[ecx]
		mov ecx, 0x1B4ADE4
		fld dword ptr[ecx]
		jmp _addr2

		END_ASM(BF2_2)

		START_ASM(BF2_3, 0x83B148, 0x83B154) // Horse camera state

		mov[esp + 0x14], ecx
		lea ecx, magic
		fld dword ptr[ecx]
		mov ecx, 0x1B4ADE4
		fld dword ptr[ecx]
		jmp _addr2

		END_ASM(BF2_3)
}
