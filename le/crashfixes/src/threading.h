#ifndef _sk_threading_h
#define _sk_threading_h

__inline bool is_magictarget_actor(int mtPtr)
{
	return mtPtr != 0 && *((int*)mtPtr) == 0x10CFC20;
}

__inline unsigned int get_magictarget_formid(int mtPtr)
{
	if (!is_magictarget_actor(mtPtr))
		return 0;

	return *((unsigned int*)(mtPtr - 0x54 + 0xC));
}

struct SkyrimLocker
{
	SkyrimLocker()
	{
		ThreadId = 0;
		Counter = 0;
	}

	void Lock()
	{
		DWORD current = GetCurrentThreadId();
		int tries = 0;
		if (current == ThreadId)
		{
			Counter++;
		}
		else
		{
			while(InterlockedCompareExchange(&ThreadId, current, 0) != 0)
				Sleep(++tries > 10000 ? 1 : 0);
			Counter = 1;
		}
	}

	void Unlock()
	{
		if (--Counter == 0)
			InterlockedCompareExchange(&ThreadId, 0, ThreadId);
	}

private:
	DWORD ThreadId;
	int Counter;
};

std::unordered_map<unsigned int, SkyrimLocker*> mt_map;
SkyrimLocker mt_locker;

__inline SkyrimLocker * get_mt_locker(unsigned int form)
{
	SkyrimLocker * result = NULL;
	mt_locker.Lock();
	auto itr = mt_map.find(form);
	if (itr != mt_map.end())
		result = itr->second;
	else
	{
		result = new SkyrimLocker();
		mt_map[form] = result;
	}
	mt_locker.Unlock();
	return result;
}

void lock_mt(int mt)
{
	unsigned int form = get_magictarget_formid(mt);
	if (form == 0)
		return;

	auto locker = get_mt_locker(form);
	if (locker != NULL)
		locker->Lock();
}

void unlock_mt(int mt)
{
	unsigned int form = get_magictarget_formid(mt);
	if (form == 0)
		return;

	auto locker = get_mt_locker(form);
	if (locker != NULL)
		locker->Unlock();
}

void FixUnsafeEffectList()
{
	/*
	(3) 0x663966, // RemoveByItem or something like that?
	(2) 0x663418, // EffectIterate
	(4) 0x664365, // unk, possibly add effect?
	(5) 0x66740F, // unk, peak value modifier effect
	(1) 0x66447F, // MagicTarget::Update (begin)
	(6) 0x663FE8, // MagicTarget::RemoveEffectsByArchetype
	(7) 0x662E89, // MagicTarget::HasMagicEffect
	(8) 0x663268, // MagicTarget::DispelAll
	(1) 0x6645DC, // MagicTarget::Update (delete)
	(9) 0x667392, // unk, peak value modifier effect
	*/

#define LOCK_MT(reg) __asm pushad \
__asm pushfd \
__asm push reg \
__asm call lock_mt \
__asm add esp, 4 \
__asm popfd \
__asm popad

#define UNLOCK_MT(reg) __asm pushad \
__asm pushfd \
__asm push reg \
__asm call unlock_mt \
__asm add esp, 4 \
__asm popfd \
__asm popad

	// 1

	START_ASM_(CF100_1_L, 0x664476, 0x66447C)

		mov eax, [ebp]
		mov edx, [eax+0x1C]

		LOCK_MT(ebp)

		jmp _addr2

		END_ASM_(CF100_1_L)

		START_ASM_(CF100_1_U, 0x664620, 0x664625)

		UNLOCK_MT(ebp)

		pop edi
		pop ebp
		add esp, 0xC

		jmp _addr2

		END_ASM_(CF100_1_U)

		// 2

		START_ASM_(CF100_2_L, 0x663410, 0x663415)

		push ecx
		mov eax, [ecx]
		mov edx, [eax+0x1C]

		LOCK_MT(ecx)

		jmp _addr2

		END_ASM_(CF100_2_L)

		START_ASM_(CF100_2_U, 0x66344E, 0x66344E + 5)

		pop esi
		pop ecx

		UNLOCK_MT(ecx)

		retn 4

		END_ASM_(CF100_2_U)

	{
		char data = 0x10;
		WriteMemory(0x663431 + 3, &data, 1);
	}

		// 3

		START_ASM_(CF100_3_L, 0x663953, 0x663958)

		mov ebp, ecx
		mov eax, [ebp]

		LOCK_MT(ebp)

		jmp _addr2

		END_ASM_(CF100_3_L)

		START_ASM_(CF100_3_U, 0x663A19, 0x663A1E)

		UNLOCK_MT(ebp)

		pop edi
		pop esi
		pop ebp
		mov al, bl

		jmp _addr2

		END_ASM_(CF100_3_U)

		// 4

		START_ASM_(CF100_4_L, 0x66435B, 0x664361)

		mov edx, [ebp]
		mov eax, [edx+0x1C]

		LOCK_MT(ebp)

		jmp _addr2

		END_ASM_(CF100_4_L)

		START_ASM_(CF100_4_U, 0x664442, 0x664447)

		UNLOCK_MT(ebx)

		mov al, 1
		pop edi
		pop esi
		pop ebp
		jmp _addr2

		END_ASM_(CF100_4_U)

		START_ASM_(CF100_4_U2, 0x664458, 0x66445D)

		UNLOCK_MT(ebx)

		add esp, 4
			pop edi
			pop esi
		jmp _addr2

		END_ASM_(CF100_4_U2)

			// 5

			START_ASM_(CF100_5_L, 0x6673FA, 0x6673FF)

			mov eax, [ecx]
			mov edx, [eax+0x1C]

			LOCK_MT(ecx)

			jmp _addr2

			END_ASM_(CF100_5_L)

			START_ASM_(CF100_5_U, 0x667564, 0x66756A)

			mov edi, [ebp+0x38]
			UNLOCK_MT(edi)

			pop edi
			pop esi
			pop ebp
			pop ebx
			mov esp, ebp
			jmp _addr2

			END_ASM_(CF100_5_U)

			START_ASM_(CF100_5_U2, 0x667590, 0x667596)

			mov edi, [ebp + 0x38]
			UNLOCK_MT(edi)

			pop edi
			pop esi
			pop ebp
			pop ebx
			mov esp, ebp
			jmp _addr2

			END_ASM_(CF100_5_U2)

			// 6

			START_ASM_(CF100_6_L, 0x663FE0, 0x663FE5)

			push ecx
			mov eax, [ecx]
			mov edx, [eax+0x1C]

			LOCK_MT(ecx)

			jmp _addr2

			END_ASM_(CF100_6_L)

			START_ASM_(CF100_6_U, 0x664056, 0x664056 + 5)

			pop edi
			pop ecx

			UNLOCK_MT(ecx)

			retn 8

			END_ASM_(CF100_6_U)

		{
			char data = 0x14;
			WriteMemory(0x663FEF + 3, &data, 1);
		}

		{
			char data = 0x18;
			WriteMemory(0x66402D + 3, &data, 1);
		}

			// 7

			START_ASM_(CF100_7_L, 0x662E80, 0x662E85)

			push ecx
			mov eax, [ecx]
			mov edx, [eax+0x1C]

			LOCK_MT(ecx)

			jmp _addr2

			END_ASM_(CF100_7_L)

			START_ASM_(CF100_7_U, 0x662EBE, 0x662EC5)

			pop esi
			mov al, bl
			pop ebx
			pop ecx

			UNLOCK_MT(ecx)

			retn 4

				END_ASM_(CF100_7_U)

			{
				char data = 0x14;
				WriteMemory(0x662E92 + 3, &data, 1);
			}

			// 8

			START_ASM_(CF100_8_L, 0x663260, 0x663265)

			push ecx
			mov eax, [ecx]
				mov edx, [eax+0x1C]

				LOCK_MT(ecx)

				jmp _addr2

			END_ASM_(CF100_8_L)

			START_ASM_(CF100_8_U, 0x66329D, 0x66329D + 5)

				pop esi
				pop ecx

				UNLOCK_MT(ecx)

				retn 4

				END_ASM_(CF100_8_U)

			{
				char data = 0x10;
				WriteMemory(0x66326F + 3, &data, 1);
			}

			// 9

			START_ASM_(CF100_9_L, 0x667381, 0x667386)

				mov edi, ecx
				mov ecx, [edi+0x38]

				LOCK_MT(ecx)

				jmp _addr2

			END_ASM_(CF100_9_L)

			START_ASM_(CF100_9_U, 0x6673D0, 0x6673D0 + 5)

				mov ecx, [edi+0x38]

				UNLOCK_MT(ecx)

				mov ecx, edi
				pop edi
				mov eax, 0x66FE30
				jmp eax

			END_ASM_(CF100_9_U)
}

#endif
