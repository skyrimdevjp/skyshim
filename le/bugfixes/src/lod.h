#pragma once

// Doesn't work, bug still appears.
/*void FixLODUnloadFastTravel()
{
	char nops[32];
	memset(nops, 0x90, 32);
	WriteMemory(0x4A62DF, nops, 0x4A62E1 - 0x4A62DF);

	START_ASM(DB24, 0x733F10, 0x733F15)

		mov al, 1
		jmp _addr2

		END_ASM(DB24)
}*/
