#pragma once

void FixSlowtimeCamera()
{
	int timeValue = 0x1B4ADE4;

	static int writeAddess[] = {
		0x83FE92,
		0x83FF49,
		0x840127,
		0x83F749,
		0x83F9EE,

		0
	};

	int index = 0;
	while (true)
	{
		int addr = writeAddess[index++];
		if (addr == 0)
			break;

		WriteMemory(addr, (char*)&timeValue, 4);
	}
}
