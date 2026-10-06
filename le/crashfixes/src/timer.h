#pragma once

/// <summary>
/// Get more accurate tick count.
/// </summary>
/// <returns></returns>
DWORD __stdcall GetTickCountNew()
{
	return timeGetTime();
}

// Needed for timeGetTime and timeBeginPeriod
#pragma comment(lib, "winmm.lib")
void HighFrequencyOSTimer()
{
	timeBeginPeriod(1);

	// Replace GetTickCount from game.
	int newAddrInt = (int)&GetTickCountNew;
	WriteMemory(0x106B144, (char*)&newAddrInt, 4);
}

// Size: 0x30
struct TimeController
{
	unsigned long long initialQueryCounter; // 0x0
	float fpsClamp; // 0x8
	float unk_C; // 0xC
	float lastMSDiff; // 0x10
	float lastMSDiffUnscaled; // 0x14
	unsigned long lastProcessedQuery; // 0x18
	unsigned long initialProcessedQuery; // 0x1C
	unsigned long unk_20; // 0x20
	unsigned long unk_24; // 0x24
	unsigned long unk_28; // 0x28
	unsigned char unk_2C; // 0x2C
	unsigned char unk_2D; // 0x2D
	unsigned short unk_2E; // 0x2E
};

struct TimeExtraData
{
	long long lastQueryCounter;
};

std::map<int, TimeExtraData*> extraData;

// For reference.
/*void original_update_total(TimeController * controller, int totalMs)
{
int v2 = totalMs - controller->initialProcessedQuery;
float v4 = 0.0f;
if (controller->unk_28)
{
controller->lastMSDiff = 0;
controller->lastMSDiffUnscaled = 0;
}
else
{
if (0.0f == controller->fpsClamp)
{
int v5 = v2 - controller->lastProcessedQuery;
int TimeControllerMaxDiff = *((int*)0x1B4ADCC);
if (v5 > TimeControllerMaxDiff)
v5 = TimeControllerMaxDiff;
v4 = (float)v5;
}
else
{
float totalMsa = controller->unk_C + controller->fpsClamp;
v2 = (unsigned __int64)(signed __int64)totalMsa + controller->lastProcessedQuery;
controller->unk_C = totalMsa - (float)((int)totalMsa);
v4 = controller->fpsClamp;
}
controller->lastProcessedQuery = v2;
controller->lastMSDiff = v4 * 0.001f;
controller->lastMSDiffUnscaled = controller->lastMSDiff;
float gTimeScaleTransition = *((float*)0x12C2410);
controller->lastMSDiff = gTimeScaleTransition * controller->lastMSDiff;
}
}*/

void new_update_total(TimeController * controller, long long totalCounter, long long prevCounter)
{
	long long v2 = totalCounter - controller->initialQueryCounter;
	double v4 = 0.0;
	if (controller->unk_28)
	{
		controller->lastMSDiff = 0;
		controller->lastMSDiffUnscaled = 0;
	}
	else
	{
		if (0.0f == controller->fpsClamp)
		{
			long long v5 = prevCounter > 0 ? (totalCounter - prevCounter) : 0;
			int TimeControllerMaxDiff = *((int*)0x1B4ADCC);
			float gCalculatedPerformanceCounterFrequency = *((float*)0x1B4ADC8);
			int frequency_t = (int)gCalculatedPerformanceCounterFrequency;
			TimeControllerMaxDiff *= frequency_t;

			if (v5 > TimeControllerMaxDiff)
				v5 = TimeControllerMaxDiff;

			v4 = (double)v5;
			if (gCalculatedPerformanceCounterFrequency > 0.0f)
				v4 /= (double)gCalculatedPerformanceCounterFrequency;

			controller->lastProcessedQuery = v2 / frequency_t;
			controller->lastMSDiffUnscaled = (float)(v4 * 0.001);
			float gTimeScaleTransition = *((float*)0x12C2410);
			controller->lastMSDiff = (float)(v4 * 0.001 * (double)gTimeScaleTransition);

			if (controller->lastMSDiff < 0.0f)
				controller->lastMSDiff = 0.0f;
			if (controller->lastMSDiffUnscaled < 0.0f)
				controller->lastMSDiffUnscaled = 0.0f;
		}
		else
		{
			float totalMsa = controller->unk_C + controller->fpsClamp;
			v2 = (long long)totalMsa + controller->lastProcessedQuery;
			controller->unk_C = totalMsa - (float)((int)totalMsa);
			v4 = controller->fpsClamp;

			controller->lastProcessedQuery = (int)v2;
			controller->lastMSDiff = (float)(v4 * 0.001);
			controller->lastMSDiffUnscaled = controller->lastMSDiff;
			float gTimeScaleTransition = *((float*)0x12C2410);
			controller->lastMSDiff = gTimeScaleTransition * controller->lastMSDiff;
		}
	}
}

void new_update(TimeController * controller)
{
	TimeExtraData * data = NULL;
	{
		auto itr = extraData.find((int)controller);
		if (itr == extraData.end())
		{
			data = new TimeExtraData();
			data->lastQueryCounter = 0;
			extraData[(int)controller] = data;
		}
		else
			data = itr->second;
	}

	long long value = 0;
	QueryPerformanceCounter((LARGE_INTEGER*)&value);
	long long prev = data->lastQueryCounter;
	data->lastQueryCounter = value;

	// Regular update for reference.
	/*{
	float frequency = *((float*)0x1B4ADC8);
	long long totalMs = value - controller->initialQueryCounter;
	long long frequency_t = (long long)frequency;
	if (frequency_t > 0)
	totalMs /= frequency_t;

	original_update_total(controller, (int)totalMs);
	}*/

	new_update_total(controller, value, prev);
}

void HighFrequencyGameTimer()
{
	START_ASM_(UP1, 0x691620, 0x691626)

		pushad
		pushfd

		push ecx
		call new_update
		add esp, 4

		popfd
		popad

		retn

		END_ASM_(UP1)
}
