#ifndef _sk_hacks_h
#define _sk_hacks_h

int customStrCmp(int a, int b)
{
	if (a == 0 || b == 0)
		return 1;

	int result = 0;
	__try
	{
		result = strcmp((const char*)a, (const char*)b);
	}
	__except (1)
	{
		result = 1;
	}

	return result;
}

int customStrCmp2(int a, int b)
{
	if (a == 0 || b == 0)
		return 1;

	int result = strcmp((const char*)a, (const char*)b);
	
	return result;
}

int customStrLen(int a)
{
	if (a == 0)
		return 0;

	return strlen((const char*)a);
}

int GetIntSeenData(int ptr)
{
	if (ptr != 0)
		return ptr;

	static int myData = 0;

	if (myData == 0)
	{
		myData = (int)(malloc(0x2C));
		int ctor = 0x6A02A0;
		_asm
		{
			pushad
				pushfd

				xor eax, eax
				push eax
				push eax
				mov ecx, myData
				call ctor

				popfd
				popad
		}
	}

	return myData;
}

int _g_cf10edx = 0;

int _tryCF10(int edxValue)
{
	static int _ourEdx = 0;
	_ourEdx = 0;

	__try
	{
		_g_cf10edx = *((int*)edxValue);
		_g_cf10edx++;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		return (int)(&_ourEdx);
	}

	return edxValue;
}

void _doCF1()
{
	static int _addr1 = 0xD573A8;
	static int _addr2 = 0xD573AE;
	{
		START_ASM1(CF1)
			START_ASM2(CF1)
			START_ASM3(CF1)

			push edx
			push ecx
			call customStrCmp
			add esp, 8

			retn

			END_ASM(CF1, _addr1, _addr2)
	};
}

void _doCF1_0()
{
	static int _addr1 = 0xD573A8;
	static int _addr2 = 0xD573AE;
	{
		START_ASM1(CF1)
			START_ASM2(CF1)
			START_ASM3(CF1)

			push edx
			push ecx
			call customStrCmp2
			add esp, 8

			retn

			END_ASM(CF1, _addr1, _addr2)
	};
}

void _doCF2()
{
	static int _addr1 = 0x46EDF0;
	static int _addr2 = 0x46EE08;
	{
		START_ASM1(CF2)
			START_ASM2(CF2)
			START_ASM3(CF2)

			mov edi, [esp + 0x48]
			jmp _addr2

			END_ASM(CF2, _addr1, _addr2)
	};
}

void _doCF3()
{
	static int _addr1 = 0x8B4371;
	static int _addr2 = 0x8B437C;
	static int _addrIsNull = 0x8B441C;
	{
		START_ASM1(CF3)
			START_ASM2(CF3)
			START_ASM3(CF3)

			test ebp, ebp
			jz CF3IsNull
			mov eax, [ebp]
			test eax, eax
			jz CF3IsNull

			jmp _addr2

		CF3IsNull :
		jmp _addrIsNull

			END_ASM(CF3, _addr1, _addr2)
	};
}

void _doCF4()
{
	static int _addr1 = 0xCEC5EC;
	static int _addr2 = 0xCEC5F2;
	static int _addrIsntNull = 0xCEC5F8;
	{
		START_ASM1(CF4)
			START_ASM2(CF4)
			START_ASM3(CF4)

			test eax, eax
			jz CF4IsNull
			cmp[eax + 0x40], 0
			jnz CF4IsNull
			jmp _addrIsntNull

		CF4IsNull :
		jmp _addr2

			END_ASM(CF4, _addr1, _addr2)
	};
}

void _doCF6()
{
	static int _addr1 = 0x4D4EB9;
	static int _addr2 = 0x4D4EBE;
	static int _addrIsNull = 0x4D4EBE;
	{
		START_ASM1(CF6)
			START_ASM2(CF6)
			START_ASM3(CF6)

			test eax, eax
			jz CF6IsNull
			mov edx, [eax + 0x74]
			jmp edx

		CF6IsNull :
		jmp _addrIsNull

			END_ASM(CF6, _addr1, _addr2)
	};
}

void _doCF7()
{
	static int _addr1 = 0x4C6031;
	static int _addr2 = 0x4C6038;
	{
		START_ASM1(CF7)
			START_ASM2(CF7)
			START_ASM3(CF7)

			push eax
			call GetIntSeenData // Our helper function, returns an empty IntSeenData if argument is 0
			add esp, 4

			mov edx, [eax]
			mov ecx, eax
			mov eax, [edx + 4]
			jmp _addr2

			END_ASM(CF7, _addr1, _addr2)
	};
}

void _doCF8()
{
	static int _addr1 = 0xA51284;
	static int _addr2 = 0xA5128A;
	{
		START_ASM1(CF8)
			START_ASM2(CF8)
			START_ASM3(CF8)

			test eax, eax
			je CF8IsNull
			push esi
			mov esi, [eax]
			push edi
			mov edi, ecx
			jmp _addr2

		CF8IsNull :
		mov eax, ecx
			retn 4

			END_ASM(CF8, _addr1, _addr2)
	};
}

void _doCF9()
{
	static int _addr1 = 0x46EE1D;
	static int _addr2 = 0x46EE23;
	{
		START_ASM1(CF9)
			START_ASM2(CF9)
			START_ASM3(CF9)

			test edx, edx
			je CF9IsNull
			call edx
			mov ebx, [esp + 0x5C]
			jmp _addr2

		CF9IsNull :
		add esp, 8
			//mov ebx, [esp+0x5C]
			mov ebx, 0
			jmp _addr2

			END_ASM(CF9, _addr1, _addr2)
	};
}

void _doCF10()
{
	static int _addr1 = 0xC27A8B;
	static int _addr2 = 0xC27A92;
	{
		START_ASM1(CF10)
			START_ASM2(CF10)
			START_ASM3(CF10)

			mov edx, [esp + 0x10]
			push edx
			call _tryCF10
			add esp, 4
			mov edx, eax
			cmp[edx], 0
			jmp _addr2

			END_ASM(CF10, _addr1, _addr2)
	};
}

void _doCF11()
{
	static int _addr1 = 0xD822D5;
	static int _addr2 = 0xD822DC;
	static int _isNullAddr = 0xD822FB;
	{
		START_ASM1(CF11)
			START_ASM2(CF11)
			START_ASM3(CF11)

			mov esi, [esi + 0xC]
			test esi, esi
			je CF11IsNull
			movzx esi, word ptr[esi + edx * 2]
			jmp _addr2

		CF11IsNull :
		jmp _isNullAddr

			END_ASM(CF11, _addr1, _addr2)
	};
}

/*void _doCF24()
{
	static int _addr1 = 0xC7A3C6;
	static int _addr2 = 0xC7A3CB;
	static int _addrOther = 0xC7A404;
	{
		START_ASM1(CF24)
			START_ASM2(CF24)
			START_ASM3(CF24)

			mov edi, [ecx+ebp*4]
			cmp edi, 0x3f800000
			je CF24Crash
			cmp edi, ebx
			jmp _addr2

		CF24Crash:
		mov [esi+0x10C], 0
			mov [esi+0x108], 0
			jmp _addrOther

			END_ASM(CF24, _addr1, _addr2)
	};
}*/

void _doCF29()
{
	static int _addr1 = 0x6F3A11;
	static int _addr2 = 0x6F3A17;
	{
		START_ASM1(CF29)
			START_ASM2(CF29)
			START_ASM3(CF29)

			mov eax, 0x1B39128
			mov eax, [eax]
			cmp eax, 85
			jb CF29Normal
			pop esi
			retn

		CF29Normal:
		mov esi, 0x106B150
			mov esi, [esi]
		jmp _addr2

			END_ASM(CF29, _addr1, _addr2)
	};
}

int _cf30_crash = 0;
int _cf30_value = 0;
int _callCF30(int val)
{
	int result = 0;
	__try
	{
		_asm
		{
			mov edx, val
			mov edx, [edx]
			mov eax, [edx + 0x1C]
			mov ecx, val
			call eax
			mov result, eax
		}
	}
	__except (1)
	{
		_cf30_crash = 1;
		return result;
	}

	_cf30_crash = 0;
	return result;
}

void _doCF30()
{
	static int _addr1 = 0xC7A3CD;
	static int _addr2 = 0xC7A3D6;
	static int _addrOther = 0xC7A404;
	{
		START_ASM1(CF30)
			START_ASM2(CF30)
			START_ASM3(CF30)

			pushad
			pushfd

			push edi
			call _callCF30
			add esp, 4
			cmp _cf30_crash, 0
			je CF30NotCrash
			popfd
			popad

			mov[esi + 0x10C], 0
			mov[esi + 0x108], 0
			jmp _addrOther

		CF30NotCrash:
		mov _cf30_value, eax
		popfd
			popad
			mov eax, _cf30_value
			jmp _addr2

			END_ASM(CF30, _addr1, _addr2)
	};
}

void _doCF49()
{
	static int _addr1 = 0x76E358;
	static int _addr2 = 0x76E365;
	{
		START_ASM1(CF49)
			START_ASM2(CF49)
			START_ASM3(CF49)

			test eax, eax
			je CF49Zero
			cmp byte ptr[eax+0x12], 0x3E
			jnz CF49Zero
			mov [esi+0x50], eax
			jmp _addr2
		CF49Zero:
		mov [esi+0x50], 0
		jmp _addr2

			END_ASM(CF49, _addr1, _addr2)
	};
}

void _doCF57()
{
	static int _addr1 = 0x437604;
	static int _addr2 = 0x43760B;
	static int _addrSkip = 0x437610;
	static int _addrZ = 0x437618;
	{
		START_ASM1(CF57)
			START_ASM2(CF57)
			START_ASM3(CF57)

			test eax, eax
			je CF57Skip
			cmp [eax], edi
			je CF57Z
			mov eax, [eax+8]
			jmp _addr2

		CF57Z:
		jmp _addrZ

		CF57Skip:
		jmp _addrSkip

			END_ASM(CF57, _addr1, _addr2)
	};
}

void _doCF58()
{
	{
		static int _addr1 = 0x7E39EC;
		static int _addr2 = 0x7E39F2;
		static int _addrSkip = 0x7E391E;
		{
			START_ASM1(CF58)
				START_ASM2(CF58)
				START_ASM3(CF58)

				test eax, eax
				je CF58Skip
				mov edi, [eax + 0x80]
				jmp _addr2

				CF58Skip :
			jmp _addrSkip

				END_ASM(CF58, _addr1, _addr2)
		};
	}

	{
		static int _addr1 = 0x657673;
		static int _addr2 = 0x65767C;
		static int _addrf = 0x4D4500;
		static int _addrj = 0x657706;
		{
			START_ASM1(CF58_2)
				START_ASM2(CF58_2)
				START_ASM3(CF58_2)

				mov edi, eax
				test eax, eax
				je CF58_2Skip
				mov ecx, edi
				call _addrf
				jmp _addrj

				CF58_2Skip:
			jmp _addrj

				END_ASM(CF58_2, _addr1, _addr2)
		};
	}

	{
		static int _addr1 = 0x6577D0;
		static int _addr2 = 0x6577D8;
		static int _addrf = 0x406C70;
		static int _addrj = 0x6577DC;
		{
			START_ASM1(CF58_3)
				START_ASM2(CF58_3)
				START_ASM3(CF58_3)

				call _addrf
				test eax, eax
				je CF58_3Skip
				mov edi, [eax+0x50]
				jmp _addrj
				
				CF58_3Skip :
			xor edi, edi
			jmp _addrj

				END_ASM(CF58_3, _addr1, _addr2)
		};
	}

	{
		static int _addr1 = 0x65FEEC;
		static int _addr2 = 0x65FEF1;
		static int _addrf = 0x403F10;
		{
			START_ASM1(CF58_4)
				START_ASM2(CF58_4)
				START_ASM3(CF58_4)

				test ecx, ecx
				je CF58_4Skip
				call _addrf
				jmp _addr2

				CF58_4Skip:
			add esp, 4
				xor eax, eax
				jmp _addr2

				END_ASM(CF58_4, _addr1, _addr2)
		};
	}

	{
		static int _addr1 = 0x8127CF;
		static int _addr2 = 0x8127D5;
		{
			START_ASM1(CF58_5)
				START_ASM2(CF58_5)
				START_ASM3(CF58_5)

				test eax, eax
				je CF58_5Skip
				mov ecx, [eax+0x80]
				jmp _addr2

				CF58_5Skip :
			xor ecx, ecx
				jmp _addr2

				END_ASM(CF58_5, _addr1, _addr2)
		};
	}
}

void _doCF59()
{
	static int _addr1 = 0x6E7F85;
	static int _addr2 = 0x6E7F91;
	{
		START_ASM1(CF59)
			START_ASM2(CF59)
			START_ASM3(CF59)

			test eax, eax
			jne CF59Skip
			mov eax, edi
		CF59Skip:
			mov ecx, [eax+0x78]
			mov edx, [esi+0x3C]
			add eax, 0x78
			mov eax, [eax+4]
			jmp _addr2

			END_ASM(CF59, _addr1, _addr2)
	};
}

void _doCF62()
{
	static int _addr1 = 0xCB0516;
	static int _addr2 = 0xCB0520;
	static int _addrJump = 0xCB055B;
	{
		START_ASM1(CF62)
			START_ASM2(CF62)
			START_ASM3(CF62)

			test eax, eax
			je CF62Skip
			mov ecx, [esp+0x34]
			fld [eax+0x8C]
			jmp _addr2

		CF62Skip:
		jmp _addrJump

			END_ASM(CF62, _addr1, _addr2)
	};
}

void _doCF63()
{
	static int _addr1 = 0x76636B;
	static int _addr2 = 0x766374;
	{
		START_ASM1(CF63)
			START_ASM2(CF63)
			START_ASM3(CF63)

			test edx, edx
			je CF63Skip
			mov eax, [edx+4]
			call eax
			cmp eax, [esp + 0x1C]
			jmp _addr2

		CF63Skip:
		xor eax, eax
			cmp eax, 1
			jmp _addr2

			END_ASM(CF63, _addr1, _addr2)
	};
}

#pragma optimize( "", off )
int _test64(int esi)
{
	if (esi == 0)
		return esi;

	__try
	{
		int a = *((int*)esi);
		return esi;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		return 0;
	}
}
#pragma optimize( "", on )

void _doCF64()
{
	static int _addr1 = 0xCAF9F7;
	static int _addr2 = 0xCAFA01;
	{
		START_ASM1(CF64)
			START_ASM2(CF64)
			START_ASM3(CF64)

			pushad
			pushfd
			push esi
			call _test64
			add esp, 4
			mov esi, eax
			popfd
			popad
			test esi, esi
			je CF64Skip
			mov edx, [esi]
			mov eax, [edx+0x4C]
			push edi
			mov ecx, esi
			call eax
			jmp _addr2

		CF64Skip:
		xor eax, eax
			jmp _addr2

			END_ASM(CF64, _addr1, _addr2)
	};
}

void _doCF66()
{
	static int _addr1 = 0x4C119E;
	static int _addr2 = 0x4C11A5;
	static int _addr3 = 0x4C11B5;
	{
		START_ASM1(CF66)
			START_ASM2(CF66)
			START_ASM3(CF66)

			test eax, eax
			je CF66Skip
			mov edx, [eax]
			mov ecx, eax
			mov eax, [edx+0x14]
			jmp _addr2
		CF66Skip:
		jmp _addr3

			END_ASM(CF66, _addr1, _addr2)
	};
}

void _doCF71()
{
	static int _addr1 = 0x690A69;
	static int _addr2 = 0x690A6F;
	static int _addr3 = 0x690A80;
	{
		START_ASM1(CF71)
			START_ASM2(CF71)
			START_ASM3(CF71)

			test eax, eax
			je CF71Skip
			mov ecx, [eax+0x24]
			add eax, 0x20
			jmp _addr2
		CF71Skip :
		jmp _addr3

			END_ASM(CF71, _addr1, _addr2)
	};
}

#pragma optimize( "", off )
int _is_valid_72_a(int r_eax)
{
	__try
	{
		float result;
		result = *((float*)r_eax);
		result = *((float*)(r_eax + 4));
		result = *((float*)(r_eax + 8));
	}
	__except (1)
	{
		return 0;
	}

	return r_eax;
}
#pragma optimize( "", on )

void _doCF72()
{
	{
		static int _addr1 = 0x6DE86A;
		static int _addr2 = 0x6DE870;

		{
			START_ASM1(CF72_0)
				START_ASM2(CF72_0)
				START_ASM3(CF72_0)

				lea eax, [ecx + 0x150]

				push eax
				call _is_valid_72_a
				add esp, 4
				jmp _addr2

				END_ASM(CF72_0, _addr1, _addr2)
		}
	};

	{
		static int _addr1 = 0x6DE873;
		static int _addr2 = 0x6DE879;

		{
			START_ASM1(CF72_1)
				START_ASM2(CF72_1)
				START_ASM3(CF72_1)

				lea eax, [ecx + 0x15C]

				push eax
				call _is_valid_72_a
				add esp, 4
				jmp _addr2

				END_ASM(CF72_1, _addr1, _addr2)
		}
	};

	{
		static int _addr1 = 0x6DE87C;
		static int _addr2 = 0x6DE882;

		{
			START_ASM1(CF72_2)
				START_ASM2(CF72_2)
				START_ASM3(CF72_2)

				lea eax, [ecx + 0x168]

				push eax
				call _is_valid_72_a
				add esp, 4
				jmp _addr2

				END_ASM(CF72_2, _addr1, _addr2)
		}
	};

	{
		static int _addr1 = 0x6DE885;
		static int _addr2 = 0x6DE88B;

		{
			START_ASM1(CF72_3)
				START_ASM2(CF72_3)
				START_ASM3(CF72_3)

				lea eax, [ecx + 0x174]

				push eax
				call _is_valid_72_a
				add esp, 4
				jmp _addr2

				END_ASM(CF72_3, _addr1, _addr2)
		}
	};

	{
		static int _addr1 = 0x6F231E;
		static int _addr2 = 0x6F2323;

		{
			START_ASM1(CF72_4)
				START_ASM2(CF72_4)
				START_ASM3(CF72_4)

				pop edi
				mov eax, esi
				pop esi
				pop ebx

				push eax
				call _is_valid_72_a
				add esp, 4
				jmp _addr2

				END_ASM(CF72_4, _addr1, _addr2)
		}
	};
}

void _doCF80()
{
	char cur = 0;
	ReadMemory(0x4BD833, &cur, 1);
	if (cur == (char)0x29)
	{
		cur = (char)0x11;
		WriteMemory(0x4BD833, &cur, 1);
	}
}

void _doCF82()
{
	static int _addr1 = 0x69B84B;
	static int _addr2 = 0x69B856;
	static int _addrj = 0x69B874;

	START_ASM(CF82)

		mov byte ptr [esp+0x20], cl
		test eax, eax
		je CF82Zero
		test byte ptr [eax+0x98], 1
		jmp _addr2

		CF82Zero:
	jmp _addrj

		END_ASM(CF82, _addr1, _addr2)
}

void _doCF83()
{
	static int _addr1 = 0x4D9D06;
	static int _addr2 = 0x4D9D0D;

	START_ASM(CF83)

		mov ecx, [esi+0x24]
		test ecx, ecx
		je CF83Zero
		movzx eax, byte ptr [ecx+0x12]
		jmp _addr2

		CF83Zero:
	mov eax, 38
	jmp _addr2

		END_ASM(CF83, _addr1, _addr2)
}

void _doCF84()
{
	static int _addr1 = 0x46CA00;
	static int _addr2 = 0x46CA06;
	static int _addrj = 0x46CA53;

	START_ASM(CF84)

		mov ebx, eax
		xor ecx, ecx
		xor ebp, ebp
		test eax, eax
		je CF84Zero
		jmp _addr2

		CF84Zero:
	jmp _addrj

		END_ASM(CF84, _addr1, _addr2)
}

void _doCF85()
{
	static int _addr1 = 0x561FF6;
	static int _addr2 = 0x561FFB;
	static int _addrj = 0x562067;

	START_ASM(CF85)

		push esi
		test ecx, ecx
		je CF85Zero
		movzx esi, byte ptr [ecx+0x12]
		jmp _addr2

		CF85Zero:
	xor al, al
		jmp _addrj

		END_ASM(CF85, _addr1, _addr2)
}

void _doCF86()
{
	static int _addr1 = 0x6BAC9A;
	static int _addr2 = 0x6BACA1;
	static int _addrj = 0x6BACAF;

	START_ASM(CF86)

		push edi
		test eax, eax
		je CF86Zero
		mov ecx, [eax+0x24]
		shr ecx, 5
		jmp _addr2

		CF86Zero:
	jmp _addrj

		END_ASM(CF86, _addr1, _addr2)
}

void _doCF93()
{
	static int _addr1 = 0x5A8805;
	static int _addr2 = 0x5A880A;
	static int _addrj = 0x5A885E;

	START_ASM(CF93)

		mov ecx, [esi+0x18]
		test ecx, ecx
		je CF93Zero
		mov edx, [ecx]
		jmp _addr2

		CF93Zero:
	jmp _addrj

		END_ASM(CF93, _addr1, _addr2)
}

/*void _debug_95()
{
	static ULONGLONG _lastPrev = 0;
	auto now = GetTickCount64();
	if (now - _lastPrev < 2000)
	{
		return;
	}
	_lastPrev = now;

	const char * msg = "Prevented that E* crash.";
	static int func = 0x8997A0;
	_asm
	{
		pushad
		pushfd
			push 1
			push 0
			push msg
			call func
			add esp, 0xC
			popfd
			popad
	}
}*/

void _doCF95()
{
	{
		static int _addr1 = 0xEBC0A6;
		static int _addr2 = 0xEBC0AC;
		START_ASM(CF95_1)

			/*pushad
			pushfd
			call _debug_95
			popfd
			popad*/
			pop edi
			pop esi
			pop ebx
			mov esp, ebp
			pop ebp
			retn 0x10

			END_ASM(CF95_1, _addr1, _addr2)
	}

	{
		static int _addr1 = 0xECD92E;
		static int _addr2 = 0xECD934;
		START_ASM(CF95_2)

			/*pushad
			pushfd
			call _debug_95
			popfd
			popad*/
			pop edi
			pop esi
			pop ebx
			mov esp, ebp
			pop ebp
			retn 0x10

			END_ASM(CF95_2, _addr1, _addr2)
	}
}

#endif
