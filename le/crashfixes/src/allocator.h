#pragma once

#include "plugin.h"

int ForceAlignHeap = 0;
int AllocMaxTries = 3;

bool CustomBlocksEnabled = false;
MemoryBlock ** CustomBlocks = NULL;

#define MAX_MEMORYBLOCK_OBJECT_SIZE 36

void _customMemoryBlock()
{
	CustomBlocks = (MemoryBlock**)malloc(MAX_MEMORYBLOCK_OBJECT_SIZE + 4);
	memset(CustomBlocks, 0, MAX_MEMORYBLOCK_OBJECT_SIZE + 4);

	int totalSizeMb = ini::Get("CustomMemoryBlockTotalSizeMb");
	if (totalSizeMb <= 0)
		return;
	if (totalSizeMb > 1024)
		totalSizeMb = 1024;

	totalSizeMb <<= 20;

	// To gather new sizes, set all 1.0 (except 0 and 4), open console in game and see the per centages. Then write them here.
	static float _sizes[(MAX_MEMORYBLOCK_OBJECT_SIZE + 4) / 4] = {
		0, // 0
		0, // 4
		8.24f, // 8
		23.84f, // 12
		11.23f, // 16
		6.85f, // 20
		22.34f, // 24
		26.73f, // 28
		25.94f, // 32
		10.03f, // 36
	};

	float totalSizes = 0.0f;
	for (int i = 0; i < (MAX_MEMORYBLOCK_OBJECT_SIZE + 4) / 4; i++)
	{
		int ns = i * 4;
		if (ForceAlignHeap > 0 && (ns % 16) != 0)
			continue;

		totalSizes += _sizes[i];
	}

	for (int i = 8; i <= MAX_MEMORYBLOCK_OBJECT_SIZE; i += 4)
	{
		if (ForceAlignHeap > 0 && (i % 16) != 0)
			continue;

		if (_sizes[i >> 2] <= 0.0f)
			continue;

		CustomBlocks[i >> 2] = new MemoryBlock(i, (unsigned int)((double)(_sizes[i >> 2] / totalSizes) * (double)totalSizeMb));
	}

	CustomBlocksEnabled = true;
}

void Custom_AllocFailed(int size, int align)
{
	ShowMessageBox("Skyrim has failed to allocate memory! Possibly running out of memory. Size / alignment of object being allocated was %d / %d. Some things you can try:\r\n1. Make sure ReduceSystemMemoryUsage=true is set in enblocal.ini - if you don't have ENB then install ENBoost and enable this option.\r\n2. Try set AlignHeapAllocate=0 in CrashFixPlugin.ini - if you get additional crashes then put back to 1.\r\n3. If it's during ShowRaceMenu then close the menu from time to time to free memory.\r\n4. Enable CustomMemoryBlock in CrashFixPlugin.ini to reduce memory fragmentation.\r\n5. If it's during ShowRaceMenu then disable UseOSAllocators=1 and re-enable after character creation is completed.", size, align);

	Crash(1);
}

int Custom_Allocate(int size, int align, int isAlign)
{
	if (ForceAlignHeap != 0)
	{
		isAlign = 1;
		if (align < 16 || (align % 16) != 0)
			align = 16;
	}

	int tries = AllocMaxTries;
	int did = 0;
	while (did < tries)
	{
		did++;

		if (CustomBlocksEnabled && size <= MAX_MEMORYBLOCK_OBJECT_SIZE)
		{
			int sz = size;
			if (ForceAlignHeap > 0)
			{
				if (sz <= 16)
					sz = 16;
				else if (sz <= 32)
					sz = 32;
			}
			else
			{
				if (sz < 8)
					sz = 8;
			}

			if ((sz % 4) != 0)
				sz = (sz >> 2) + 1;
			else
				sz = sz >> 2;

			MemoryBlock * b = CustomBlocks[sz];
			if (b != NULL && b->Ok(sz, isAlign != 0 ? align : 0))
			{
				int result = b->Allocate();
				if (result != 0)
					return result;
			}
		}

		{
			int result = 0;
			if (isAlign != 0 && align > 0)
				result = (int)_aligned_malloc(size, align);
			else
				result = (int)malloc(size);

			if (result != 0)
				return result;
		}
	}

	Custom_AllocFailed(size, isAlign != 0 ? align : 0);
	return 0;
}

void Custom_Free(int pMem, int isAlign)
{
	if (ForceAlignHeap != 0)
		isAlign = 1;

	if (CustomBlocksEnabled)
	{
		if (ForceAlignHeap > 0)
		{
			for (int i = 16; i <= MAX_MEMORYBLOCK_OBJECT_SIZE; i += 16)
			{
				MemoryBlock * b = CustomBlocks[i >> 2];
				if (b && b->Free(pMem))
					return;
			}
		}
		else
		{
			for (int i = 8; i <= MAX_MEMORYBLOCK_OBJECT_SIZE; i += 4)
			{
				MemoryBlock * b = CustomBlocks[i >> 2];
				if (b && b->Free(pMem))
					return;
			}
		}
	}

	if (isAlign != 0)
		_aligned_free((void*)pMem);
	else
		free((void*)pMem);
}

int Custom_Reallocate(int pMem, int size, int align, int isAlign)
{
	if (ForceAlignHeap != 0)
	{
		isAlign = 1;
		if (align < 16 || (align % 16) != 0)
			align = 16;
	}

	if (CustomBlocksEnabled)
	{
		char data[MAX_MEMORYBLOCK_OBJECT_SIZE];
		int oldSize = 0;
		bool wasInCustomBlock = false;
		if (ForceAlignHeap > 0)
		{
			for (int i = 16; i <= MAX_MEMORYBLOCK_OBJECT_SIZE; i += 16)
			{
				MemoryBlock * b = CustomBlocks[i >> 2];
				if (b && b->Free(pMem, data))
				{
					oldSize = b->ObjectSize;
					wasInCustomBlock = true;
					break;
				}
			}
		}
		else
		{
			for (int i = 8; i <= MAX_MEMORYBLOCK_OBJECT_SIZE; i += 4)
			{
				MemoryBlock * b = CustomBlocks[i >> 2];
				if (b && b->Free(pMem))
				{
					oldSize = b->ObjectSize;
					wasInCustomBlock = true;
					break;
				}
			}
		}

		if (wasInCustomBlock)
		{
			int result = Custom_Allocate(size, align, isAlign);
			memcpy((void*)result, data, oldSize < size ? oldSize : size);
			return result;
		}
	}

	int result = 0;
	if (isAlign != 0 && align > 0)
		result = (int)_aligned_realloc((void*)pMem, size, align);
	else
		result = (int)realloc((void*)pMem, size);

	if (result == 0)
	{
		Custom_AllocFailed(size, isAlign != 0 ? align : 0);
		return 0;
	}

	return result;
}

void _custom_initMemory(int v1)
{
	memset((void*)(v1 + 16), 0, 0x1F4);

	// Heap count for iterating ?
	*((UInt16*)(v1 + 2)) = 0; // default is set 3

							  // This function must be called otherwise animations will not work if preloading animations
	{
		static int _fn = 0x789110;
		_asm
		{
			pushad
			pushfd
				call _fn
				popfd
				popad
		}
	}

	int lm = 0;

	// Setup heap list.
	/*{
	int mem = _alloc_skyrim(0xC);
	memset((void*)mem, 0, 0xC);
	*((int*)(v1 + 8)) = mem;

	lm = mem;
	}*/

	// Setup default heap. a.k.a. block #1
	/*{
	int mem = _alloc_skyrim(0x158);
	int maxSize = 256 << 20; // any size is allowed
	int initSize = 0x5500000;
	_ctor_file(mem, maxSize, initSize, "Default Heap", 0, 1);
	*((int*)(v1 + 24)) = mem;
	if (lm)
	*((int*)(lm + 0)) = mem;
	}*/

	// Setup static heap.
	/*{
	int mem = _alloc_skyrim(0x24);
	int size = 0x40000; // any size is allowed
	_ctor_static(mem, size, "Static Heap", 0);
	*((int*)(v1 + 20)) = mem;
	*((int*)(v1 + 412)) = mem;
	*((int*)(v1 + 28)) = mem;
	if (lm)
	*((int*)(lm + 4)) = mem;
	}*/

	// Setup file heap.
	/*{
	int mem = _alloc_skyrim(0x158);
	int maxSize = 0x4000000; // any size is allowed
	int initSize = 0x200000;
	_ctor_file(mem, maxSize, initSize, "File Heap", 0, 1);
	*((int*)(v1 + 48)) = mem;
	if (lm)
	*((int*)(lm + 8)) = mem;
	}*/

	*((UInt16*)(v1 + 4)) = 0;
}

void _doCF79()
{
	ForceAlignHeap = ini::Get("AlignHeapAllocate", 0);

	// Disable memory initialization, we don't need to allocate pages anymore.
	{
		// This disables default heap (a.k.a memory block 1), static heap and file heap.
		{
			static int _addr1 = 0x687E20;
			static int _addr2 = 0x687E29;
			{
				START_ASM1(CF79_0)
					START_ASM2(CF79_0)
					START_ASM3(CF79_0)

					push ecx
					call _custom_initMemory
					add esp, 4
					retn

					END_ASM(CF79_0, _addr1, _addr2)
			}
		}

		// This disables "scrap" heap (a.k.a memory block 2).
		{
			static int _addr1 = 0x687B00;
			static int _addr2 = 0x687B05;
			{
				START_ASM1(CF79_1)
					START_ASM2(CF79_1)
					START_ASM3(CF79_1)

					retn

					END_ASM(CF79_1, _addr1, _addr2)
			}
		}
	}

	// Overwrite Heap::Allocate so we can use OS allocator.
	{
		static int _addr1 = 0xA48D60;
		static int _addr2 = 0xA48D68;
		{
			START_ASM1(CF79_2)
				START_ASM2(CF79_2)
				START_ASM3(CF79_2)

				mov eax, [esp + 0 + 4]
				mov ecx, [esp + 0 + 8]
				movzx edx, byte ptr[esp + 0 + 0xC]
				push edx
				push ecx
				push eax
				call Custom_Allocate
				add esp, 0xC
				retn 0xC

				END_ASM(CF79_2, _addr1, _addr2)
		}
	}

	// Overwrite Heap::Free so we can use OS allocator.
	{
		static int _addr1 = 0xA487B4;
		static int _addr2 = 0xA487B9;
		{
			START_ASM1(CF79_3)
				START_ASM2(CF79_3)
				START_ASM3(CF79_3)

				movzx ecx, byte ptr[esp + 0 + 8]
				push ecx
				push eax
				call Custom_Free
				add esp, 8
				retn 8

				END_ASM(CF79_3, _addr1, _addr2)
		}
	}

	// Overwrite Heap::Reallocate so we can use OS allocator.
	{
		static int _addr1 = 0xA48F60;
		static int _addr2 = 0xA48F66;
		{
			START_ASM1(CF79_4)
				START_ASM2(CF79_4)
				START_ASM3(CF79_4)

				movzx edx, byte ptr[esp + 0 + 0x10]
				push edx
				mov eax, [esp + 4 + 8]
				mov ecx, [esp + 4 + 4]
				mov edx, [esp + 4 + 0xC]
				push edx
				push eax
				push ecx
				call Custom_Reallocate
				add esp, 0x10

				retn 0x10

				END_ASM(CF79_4, _addr1, _addr2)
		}
	}
}

void _doCF81()
{
	// Overwrite unknown allocate.
	{
		static int _addr1 = 0xA49530;
		static int _addr2 = 0xA49535;
		{
			START_ASM1(CF81_7)
				START_ASM2(CF81_7)
				START_ASM3(CF81_7)

				mov eax, [esp + 0 + 4]
				push 1
				push 0x10 //push 4
				push eax
				call Custom_Allocate
				add esp, 0xC

				retn 8

				END_ASM(CF81_7, _addr1, _addr2)
		}
	}

	// Overwrite unknown free.
	{
		static int _addr1 = 0xA495F0;
		static int _addr2 = 0xA495F6;
		{
			START_ASM1(CF81_6)
				START_ASM2(CF81_6)
				START_ASM3(CF81_6)

				mov eax, [esp + 0 + 4]
				push 1
				push eax
				call Custom_Free
				add esp, 8

				retn 4

				END_ASM(CF81_6, _addr1, _addr2)
		}
	}

	char nops[0x80];
	for (int i = 0; i < 0x80; i++) nops[i] = (char)0x90;

	// ...
	{
		WriteMemory(0xA49150, nops, 3); // inc()
		WriteMemory(0xA49510, nops, 0xA49523 - 0xA49510); // dec()
		WriteMemory(0xA48AC0, nops, 5); // init unknown memory manager
		WriteMemory(0xA49673, nops, 6); // unk array allocator init something
	}

	// This is used to make sure we didn't make a mistake anywhere.
	{
		static int _addr1 = 0xA48890;
		static int _addr2 = 0xA48896;
		{
			START_ASM1(CF81_8)
				START_ASM2(CF81_8)
				START_ASM3(CF81_8)

				xor eax, eax
				retn

				END_ASM(CF81_8, _addr1, _addr2)
		}
	}

	// Get unknown memory manager.
	{
		static int _addr1 = 0xA49450;
		static int _addr2 = 0xA49455;
		{
			START_ASM1(CF81_9)
				START_ASM2(CF81_9)
				START_ASM3(CF81_9)

				xor eax, eax
				retn

				END_ASM(CF81_9, _addr1, _addr2)
		}
	}

	// Unknown, called in destructor and some other places.
	{
		static int _addr1 = 0xA49800;
		static int _addr2 = 0xA49807;
		{
			START_ASM1(CF81_10)
				START_ASM2(CF81_10)
				START_ASM3(CF81_10)

				retn

				END_ASM(CF81_10, _addr1, _addr2)
		}
	}

	// Unknown, used in path finding and some other havok functions.
	{
		static int _addr1 = 0xA49770;
		static int _addr2 = 0xA49776;
		{
			START_ASM1(CF81_11)
				START_ASM2(CF81_11)
				START_ASM3(CF81_11)

				retn 8

				END_ASM(CF81_11, _addr1, _addr2)
		}
	}

	// Allocate something.
	{
		static int _addr1 = 0xA4893C;
		static int _addr2 = 0xA48942;
		static int _addrj = 0xA48959;
		{
			START_ASM1(CF81_12)
				START_ASM2(CF81_12)
				START_ASM3(CF81_12)

				jmp _addrj

				END_ASM(CF81_12, _addr1, _addr2)
		}
	}
}

int _alloc_skyrim(int nsize, int alignment, int isAligned)
{
	int result = 0;
	static int _func = 0xA48D60;
	_asm
	{
		pushad
		pushfd

			push isAligned
			push alignment
			push nsize
			mov ecx, 0x1B418B0
			//mov ecx, [ecx]
			call _func
			mov result, eax

			popfd
			popad
	}
	return result;
}

void _free_skyrim(int pMem, int isAligned)
{
	static int _func = 0xA487B0;
	_asm
	{
		pushad
		pushfd

			push isAligned
			push pMem
			mov ecx, 0x1B418B0
			//mov ecx, [ecx]
			call _func

			popfd
			popad
	}
}

/*void _ctor_static(int thisPtr, int nsize, const char * name, int unkValue)
{
static int _func = 0xA4DB10;
_asm
{
pushad
pushfd
mov ecx, thisPtr
push unkValue
push name
push nsize
call _func
popfd
popad
}
}

void _ctor_file(int thisPtr, int maxSize, int initSize, const char * name, int unkValue1, int unkValue2)
{
static int _func = 0xA4DCF0;
_asm
{
pushad
pushfd
mov ecx, thisPtr
push unkValue2
push unkValue1
push name
push initSize
push maxSize
call _func
popfd
popad
}
}*/

void _writeMemInfo(int hadOpen)
{
	if ((hadOpen & 0xFF) != 0)
		return;

	if (!CustomBlocksEnabled)
		return;

	for (int i = 8; i <= MAX_MEMORYBLOCK_OBJECT_SIZE; i += 4)
	{
		MemoryBlock * mb = CustomBlocks[i >> 2];
		if (!mb)
			continue;

		PrintConsole("Memory block (%02u) current: %.2f %%, highest: %.2f %%", mb->ObjectSize, mb->GetFullPercent(), mb->MaxFull);
	}
}

bool ListenMemBlockInfo = false;

void _memBlockInfo()
{
	ListenMemBlockInfo = true;
	InstallUpdater();

	static int _addr1 = 0x847241;
	static int _addr2 = 0x847246;
	static int _addrf = 0xA5CE90;
	START_ASM(INF1)

		call _addrf
		pushad
		pushfd
		push eax
		call _writeMemInfo
		add esp, 4
		popfd
		popad
		jmp _addr2

		END_ASM(INF1, _addr1, _addr2)
}
