#pragma once

void FixLipSync()
{
	char data = (char)0xEB;
	WriteMemory(0x483CBF, &data, 1);
	//WriteMemory(0x483F63, &data, 1);
}
