#pragma once

int havokFPSCap = 60;
bool havokFPSInit = false;

float havok_fraction = 0.0f;
float min_havok_time = 0.0f;

void new_update_havok_time(int _time_diff, bool isComplexMode)
{
	if (!havokFPSInit)
	{
		havokFPSInit = true;

		havok_fraction = 0.0f;
		min_havok_time = 1.0f / (float)havokFPSCap + 0.00001f;
	}

	float time_diff = *((float*)&_time_diff);
	float * gLastHavokRealTimeDiff = (float*)0x12D18E4;
	*gLastHavokRealTimeDiff = time_diff;

	float maxTime = 0.0f;
	if (isComplexMode)
		maxTime = *((float*)0x12D19C4); // fMaxTimeComplex:Havok
	else
		maxTime = *((float*)0x12D19E8); // fMaxTime:Havok

	float * gLastHavokMaxTimeDiff = (float*)0x12D18E0;
	float gTimeScaleTransition = *((float*)0x12C2410);
	*gLastHavokMaxTimeDiff = maxTime * gTimeScaleTransition;

	float maxPhysicsSteps = 0.0f;
	if (isComplexMode)
		maxPhysicsSteps = *((int*)0x12D19B8); // uMaxNumPhysicsStepsPerUpdateComplex:Havok
	else
		maxPhysicsSteps = *((int*)0x12D19AC); // uMaxNumPhysicsStepsPerUpdate:Havok

	if (maxPhysicsSteps < 0.0f)
		maxPhysicsSteps *= -1.0f;

	//float * havokCatchup = (float*)0x1BB5E20;

	float maxDiff = *gLastHavokMaxTimeDiff * maxPhysicsSteps;
	float totalHavokTime = /**havokCatchup + */time_diff;

	{
		float prev = totalHavokTime;
		totalHavokTime += havok_fraction;
		if (totalHavokTime < min_havok_time * gTimeScaleTransition)
		{
			totalHavokTime = 0.0f;
			havok_fraction += prev;
		}
		else
			havok_fraction = 0.0f;
	}

	if (totalHavokTime < 0.0f)
		totalHavokTime = 0.0f;

	if (maxDiff <= totalHavokTime)
		totalHavokTime = maxDiff;

	float * result = (float*)0x12D18DC;
	*result = totalHavokTime;
	//*havokCatchup = *havokCatchup + time_diff - totalHavokTime;
}

void CapHavokFPS()
{
	havokFPSCap = ini::Get("CapHavokFPS");

	if (havokFPSCap == 1)
		havokFPSCap = 60;

	START_ASM(BF3_1, 0xD0DB50, 0xD0DB59)

		mov eax, [esp + 4]
		xor ecx, ecx
		mov cl, byte ptr[esp + 8]
		push ecx
		push eax
		call new_update_havok_time
		add esp, 8
		retn

		END_ASM(BF3_1)
}
