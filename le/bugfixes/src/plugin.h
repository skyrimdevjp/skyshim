#pragma once

#include "plugin_header.h"

struct ini
{
	static int Get(const char * name, int missing = -1);
	static float GetFloat(const char * name);
	static void Set(const char * name, int value);
};

#include "perk_apply.h"
#include "vertical_sens.h"
#include "lip_sync.h"
#include "slowtime_camera.h"
#include "lod.h"
#include "havok.h"

typedef void(*PatchDelegate)();

struct PatchInfo
{
	PatchInfo(PatchDelegate func, const char * name, const char * notName1 = NULL, const char * notName2 = NULL, const char * reqName1 = NULL)
	{
		Func = func;
		Name = name;
		NotName1 = notName1;
		NotName2 = notName2;
		ReqName1 = reqName1;
	}

	PatchDelegate Func;
	const char * Name;
	const char * NotName1;
	const char * NotName2;
	const char * ReqName1;

	void Do()
	{
		int missing = -1;

		int enabled = ini::Get(Name, missing);
		if (enabled <= 0)
			return;

		if (NotName1 != NULL)
		{
			int enabled2 = ini::Get(NotName1);
			if (enabled2 > 0)
				return;
		}

		if (NotName2 != NULL)
		{
			int enabled2 = ini::Get(NotName2);
			if (enabled2 > 0)
				return;
		}

		if (ReqName1 != NULL)
		{
			int enabled2 = ini::Get(ReqName1);
			if (enabled2 <= 0)
				return;
		}

		if (Func == NULL)
			return;

		Func();
	}
};

struct plugin
{
	static PatchInfo * GetInfo(int index)
	{
		if (index < 0)
			return NULL;

		static PatchInfo patches[] = {
			PatchInfo(FixPerkDoubleApply, "FixPerkDoubleApply"),
			PatchInfo(FixVerticalLookSensitivity, "FixVerticalLookSensitivity"),
			PatchInfo(FixLipSync, "FixLipSync"),
			PatchInfo(FixSlowtimeCamera, "FixSlowtimeCamera"),
			//PatchInfo(FixLODUnloadFastTravel, "FixLODUnloadFastTravel"),
			PatchInfo(CapHavokFPS, "CapHavokFPS"),

			// End.
			PatchInfo(NULL, NULL)
		};

		int i = 0;
		while (patches[i].Name != NULL)
		{
			if (i == index)
				return &patches[i];

			i++;
		}

		return NULL;
	}
};
