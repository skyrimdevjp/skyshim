#pragma once

#ifdef _STRING_DEBUG

#include <sstream>

int _ok_debug = 0;

void _debug1(int type, int value)
{
	/*if (type == 0)
	{
		if(_ok_debug != 0)
			WriteDebug("Read from storage #1: %d", (value & 0xFFFF));
	}
	else if (type == 1)
	{
		if (_ok_debug != 0)
			WriteDebug("Read from storage #2: %d", value);
	}
	else if (type == 2)
		WriteDebug("Write to storage #1: %d", value);
	else if (type == 3)
		WriteDebug("Write to storage #2: %d", value);*/
}

static int _addr_idx = 0;
static int _addr_len = 0;

std::stringstream _ss_buf;
int _ss_count = 0;

void _debug_flush()
{
	if (_ss_count <= 0)
		return;

	WriteDebug(_ss_buf.str());
	_ss_buf = std::stringstream();
	_ss_count = 0;
}

#define CBUF_SIZE (65536 + 128)
#define CBUF_FLUSH 512
void _debug_read(int idx, const char ** str)
{
	/*if (_ok_debug == 0)
		return;*/

	//WriteDebug("Read : [%06d / %d] \"%s\"", idx, _addr_len, *str);
	static char _cbuf[CBUF_SIZE];
	_snprintf_s(_cbuf, CBUF_SIZE, "Read : [%06d / %d] \"%s\"\n", idx, _addr_len, *str);
	_ss_buf << _cbuf;
	_ss_count++;

	if (_ss_count >= CBUF_FLUSH)
		_debug_flush();
}

void _debug_write(int idx, const char ** str)
{
	/*if (_ok_debug == 0)
		return;*/

	//WriteDebug("Write: [%06d / %d] \"%s\"", idx, _addr_len, *str);
	static char _cbuf[CBUF_SIZE];
	_snprintf_s(_cbuf, CBUF_SIZE, "Write: [%06d / %d] \"%s\"\n", idx, _addr_len, *str);
	_ss_buf << _cbuf;
	_ss_count++;

	if (_ss_count >= CBUF_FLUSH)
		_debug_flush();
}

void _change_debug()
{
	// C545A7
	/*{
		static int _addr1 = 0x68225D;
		static int _addr2 = 0x682262;
		static int _addr3 = 0x6820C0;
		{
			START_ASM1(CF75_30)
				START_ASM2(CF75_30)
				START_ASM3(CF75_30)

				mov _ok_debug, 1
				call _addr3
				mov _ok_debug, 0

				pushad
				pushfd
				call _debug_flush
				popfd
				popad

				jmp _addr2

				END_ASM(CF75_30, _addr1, _addr2)
		};
	};
	// C4CFA2
	{
		static int _addr1 = 0x6816A3;
		static int _addr2 = 0x6816A8;
		static int _addr3 = 0x67E020;
		{
			START_ASM1(CF75_43)
				START_ASM2(CF75_43)
				START_ASM3(CF75_43)

				mov _ok_debug, 1
				call _addr3
				mov _ok_debug, 0

				pushad
				pushfd
				call _debug_flush
				popfd
				popad

				jmp _addr2

				END_ASM(CF75_43, _addr1, _addr2)
		};
	};*/

	// read pointer
	{
		static int _addr1 = 0xC40150;
		static int _addr2 = 0xC40155;

		static int _addr_esp = 0;
		static int _addr_str = 0;
		{
			START_ASM1(CF75_40)
				START_ASM2(CF75_40)
				START_ASM3(CF75_40)

				mov eax, [esp]
				mov _addr_esp, eax
				mov eax, offset CF75_40After
				mov [esp], eax
				mov eax, [esp+8]
				mov _addr_str, eax
				sub esp, 8
				push ebx
				push esi
				jmp _addr2

				CF75_40After:
				pushad
					pushfd
					mov eax, _addr_str
					push eax
					mov eax, _addr_idx
					push eax
					xor eax, eax
					mov _addr_str, eax
					mov _addr_idx, eax
					call _debug_read
					add esp, 8
					popfd
					popad
					jmp _addr_esp

					END_ASM(CF75_40, _addr1, _addr2)
		};
	};

	// write pointer
	{
		static int _addr1 = 0xC40710;
		static int _addr2 = 0xC40717;

		static int _addr_esp = 0;
		static int _addr_str = 0;
		{
			START_ASM1(CF75_41)
				START_ASM2(CF75_41)
				START_ASM3(CF75_41)

				mov eax, [esp]
				mov _addr_esp, eax
				mov eax, offset CF75_41After
				mov [esp], eax
				mov eax, [esp + 8]
				mov _addr_str, eax
				sub esp, 0x10
				push esi
				mov esi, [ecx+4]
				jmp _addr2

				CF75_41After:
			pushad
				pushfd
				mov eax, _addr_str
				push eax
				mov eax, _addr_idx
				push eax
				xor eax, eax
				mov _addr_str, eax
				mov _addr_idx, eax
				call _debug_write
				add esp, 8
				popfd
				popad
				jmp _addr_esp

				END_ASM(CF75_41, _addr1, _addr2)
		};
	};

	// More fixes.
	/*{
		// C402F0
		{
			static int _addr1 = 0xC402F0;
			static int _addr2 = 0xC402F8;
			{
				START_ASM1(CF75_45)
					START_ASM2(CF75_45)
					START_ASM3(CF75_45)

					mov edx, [ecx + 0x1E]
					mov eax, [esp + 4]

					jmp _addr2

					END_ASM(CF75_45, _addr1, _addr2)
			};
		};
		// C46F60
		{
			static int _addr1 = 0xC46F60;
			static int _addr2 = 0xC46F68;
			{
				START_ASM1(CF75_47)
					START_ASM2(CF75_47)
					START_ASM3(CF75_47)

					mov edx, [ecx + 0x1E]
					mov eax, [esp + 4]

					jmp _addr2

					END_ASM(CF75_47, _addr1, _addr2)
			};
		};
		// C6B1D0
		{
			static int _addr1 = 0xC6B1D0;
			static int _addr2 = 0xC6B1D8;
			{
				START_ASM1(CF75_48)
					START_ASM2(CF75_48)
					START_ASM3(CF75_48)

					mov edx, [ecx + 0x1E]
					mov eax, [esp + 4]

					jmp _addr2

					END_ASM(CF75_48, _addr1, _addr2)
			};
		};
		// C41AF0
		{
			static int _addr1 = 0xC41AF0;
			static int _addr2 = 0xC41AF8;
			{
				START_ASM1(CF75_49)
					START_ASM2(CF75_49)
					START_ASM3(CF75_49)

					mov edx, [ecx + 4]
					mov eax, [esp + 4]

					jmp _addr2

					END_ASM(CF75_49, _addr1, _addr2)
			};
		};
		// C3DFA0
		{
			static int _addr1 = 0xC3DFA0;
			static int _addr2 = 0xC3DFAC;
			{
				START_ASM1(CF75_46)
					START_ASM2(CF75_46)
					START_ASM3(CF75_46)

					mov eax, [esp+4]

					jmp _addr2

					END_ASM(CF75_46, _addr1, _addr2)
			};
		};
	}*/
}

#endif

// 0xC3FEF0
void _change_read()
{
	// 0xC3FF10
	{
		static int _addr1 = 0xC3FF10;
		static int _addr2 = 0xC3FF16;
		{
			START_ASM1(CF75_1)
				START_ASM2(CF75_1)
				START_ASM3(CF75_1)

				mov [esi+0xC], eax
				mov edx, [ebx]

				jmp _addr2

				END_ASM(CF75_1, _addr1, _addr2)
		};
	};
	
	// 0xC3FF28
	{
		static int _addr1 = 0xC3FF28;
		static int _addr2 = 0xC3FF31;
		static int _badloc = 0xC3FF48;
		{
			START_ASM1(CF75_2)
				START_ASM2(CF75_2)
				START_ASM3(CF75_2)

				xor ecx, ecx
				mov cx, [esp+0xC]
				cmp cx, 0xFFFF
#ifdef _STRING_DEBUG
				pushad
				pushfd
				push ecx
				push 0
				call _debug1
				add esp, 8
				popfd
				popad
#endif
				je CF75_2_again
				mov[esi + 0xC], ecx
#ifdef _STRING_DEBUG
				mov _addr_len, ecx
#endif
				jmp _addr2

				CF75_2_again:
			mov edx, [ebx]
				mov edx, [edx+0x10]
				lea eax, [esp+0xC]
				push eax
				push 4
				mov ecx, ebx
				call edx
				test eax, eax
				jnz CF75_2_bad
				mov ecx, [esp+0xC]
				mov [esi+0xC], ecx
#ifdef _STRING_DEBUG
				mov _addr_len, ecx
#endif
#ifdef _STRING_DEBUG
				pushad
				pushfd
				push ecx
				push 1
				call _debug1
				add esp, 8
				popfd
				popad
#endif
				jmp _addr2

				CF75_2_bad:
			jmp _badloc

				END_ASM(CF75_2, _addr1, _addr2)
		};
	};

	// 0xC3FF48
	{
		static int _addr1 = 0xC3FF48;
		static int _addr2 = 0xC3FF69;
		static int _loc_0 = 0xC40146;
		{
			START_ASM1(CF75_3)
				START_ASM2(CF75_3)
				START_ASM3(CF75_3)

				mov eax, [esi+0xC]
				setz cl
				mov byte ptr [esp+9], cl
				test eax, eax
				jz CF75_3_loc0
				mov edx, ds:[0x110D124]
				mov ecx, [esp+0x18]
				jmp _addr2

				CF75_3_loc0:
			jmp _loc_0

				END_ASM(CF75_3, _addr1, _addr2)
		};
	};

	// 0xC3FF7A
	{
		static int _addr1 = 0xC3FF7A;
		static int _addr2 = 0xC3FF81;
		{
			START_ASM1(CF75_4)
				START_ASM2(CF75_4)
				START_ASM3(CF75_4)

				mov [esi+8], eax
				cmp ecx, [esi+0xC]

				jmp _addr2

				END_ASM(CF75_4, _addr1, _addr2)
		};
	};

	// 0xC3FF86
	{
		static int _addr1 = 0xC3FF86;
		static int _addr2 = 0xC3FF8C;
		{
			START_ASM1(CF75_5)
				START_ASM2(CF75_5)
				START_ASM3(CF75_5)

				mov edx, edi
				lea ebp, [eax + edx * 4]

				jmp _addr2

				END_ASM(CF75_5, _addr1, _addr2)
		};
	};

	// 0xC3FFC8
	{
		static int _addr1 = 0xC3FFC8;
		static int _addr2 = 0xC3FFCD;
		{
			START_ASM1(CF75_6)
				START_ASM2(CF75_6)
				START_ASM3(CF75_6)

				inc edi
				cmp edi, [esi+0xC]

				jmp _addr2

				END_ASM(CF75_6, _addr1, _addr2)
		};
	};

	// 0xC40004
	{
		static int _addr1 = 0xC40004;
		static int _addr2 = 0xC4000A;
		{
			START_ASM1(CF75_7)
				START_ASM2(CF75_7)
				START_ASM3(CF75_7)

				mov ecx, [esi+0xC]
				mov edi, eax

				jmp _addr2

				END_ASM(CF75_7, _addr1, _addr2)
		};
	};

	// 0xC400D8
	{
		static int _addr1 = 0xC400D8;
		static int _addr2 = 0xC400DD;
		{
			START_ASM1(CF75_8)
				START_ASM2(CF75_8)
				START_ASM3(CF75_8)

				mov ecx, [esp+0x24]

				jmp _addr2

				END_ASM(CF75_8, _addr1, _addr2)
		};
	};

	// 0xC400F6
	{
		static int _addr1 = 0xC400F6;
		static int _addr2 = 0xC400FB;
		{
			START_ASM1(CF75_9)
				START_ASM2(CF75_9)
				START_ASM3(CF75_9)

				mov edx, [esi]
				mov ecx, ebp

				jmp _addr2

				END_ASM(CF75_9, _addr1, _addr2)
		};
	};

	// 0xC4010E
	{
		static int _addr1 = 0xC4010E;
		static int _addr2 = 0xC40116;
		{
			START_ASM1(CF75_10)
				START_ASM2(CF75_10)
				START_ASM3(CF75_10)

				mov [esp+0x24], ebp
				cmp ebp, [esi+0xC]

				jmp _addr2

				END_ASM(CF75_10, _addr1, _addr2)
		};
	};

	// 0xC4012A
	{
		static int _addr1 = 0xC4012A;
		static int _addr2 = 0xC4012F;
		{
			START_ASM1(CF75_11)
				START_ASM2(CF75_11)
				START_ASM3(CF75_11)

				mov eax, [esp+0x24]

				jmp _addr2

				END_ASM(CF75_11, _addr1, _addr2)
		};
	};
}

void _change_write()
{
	// 0xC403B9
	{
		static int _addr1 = 0xC403B9;
		static int _addr2 = 0xC403BE;
		{
			START_ASM1(CF75_12)
				START_ASM2(CF75_12)
				START_ASM3(CF75_12)

				mov ecx, [eax+0xC]
				push edi

				jmp _addr2

				END_ASM(CF75_12, _addr1, _addr2)
		};
	};

	// 0xC403E3
	{
		static int _addr1 = 0xC403E3;
		static int _addr2 = 0xC403F3;
		static unsigned int _ourValue = 0xFFFFFFFF;
		static unsigned int * _ourPtr = &_ourValue;
		{
			START_ASM1(CF75_13)
				START_ASM2(CF75_13)
				START_ASM3(CF75_13)

				mov edx, [edi]
				mov edx, [edx+0x14]
				mov eax, [esp+0x10]
#ifdef _STRING_DEBUG
				pushad
				pushfd
				push eax
				push 2
				call _debug1
				add esp, 8
				popfd
				popad
#endif
				cmp eax, 0xFFF0
				jg CF75_13_our
				lea eax, [esp+0x10]
				push eax
				push 2
				mov ecx, edi
				call edx
#ifdef _STRING_DEBUG
				mov ebx, [esp+0x10]
				mov _addr_len, ebx
#endif
				jmp _addr2

				CF75_13_our:
				mov eax, _ourPtr
				push eax
				push 2
					mov ecx, edi
					call edx
					mov edx, [edi]
					mov edx, [edx+0x14]
#ifdef _STRING_DEBUG
					mov eax, [esp+0x10]
					pushad
					pushfd
					push eax
					push 3
					call _debug1
					add esp, 8
					popfd
					popad
#endif
					lea eax, [esp+0x10]
					push eax
					push 4
					mov ecx, edi
					call edx

#ifdef _STRING_DEBUG
					mov ebx, [esp + 0x10]
					mov _addr_len, ebx
#endif
				
				jmp _addr2

				END_ASM(CF75_13, _addr1, _addr2)
		};
	};
}

// 0xC3FBD0
void _change_reset()
{
	// 0xC3FC10
	{
		static int _addr1 = 0xC3FC10;
		static int _addr2 = 0xC3FC16;
		{
			START_ASM1(CF75_14)
				START_ASM2(CF75_14)
				START_ASM3(CF75_14)

				xor edi, edi
				cmp eax, [esi + 0xC]

				jmp _addr2

				END_ASM(CF75_14, _addr1, _addr2)
		};
	};

	// 0xC3FC20
	{
		static int _addr1 = 0xC3FC20;
		static int _addr2 = 0xC3FC26;
		{
			START_ASM1(CF75_15)
				START_ASM2(CF75_15)
				START_ASM3(CF75_15)

				mov edx, [esi + 8]
				mov ecx, edi

				jmp _addr2

				END_ASM(CF75_15, _addr1, _addr2)
		};
	};

	// 0xC3FC2E
	{
		static int _addr1 = 0xC3FC2E;
		static int _addr2 = 0xC3FC33;
		{
			START_ASM1(CF75_16)
				START_ASM2(CF75_16)
				START_ASM3(CF75_16)

				inc edi
				cmp edi, [esi + 0xC]

				jmp _addr2

				END_ASM(CF75_16, _addr1, _addr2)
		};
	};

	// 0xC3FC5E
	{
		static int _addr1 = 0xC3FC5E;
		static int _addr2 = 0xC3FC63;
		{
			START_ASM1(CF75_17)
				START_ASM2(CF75_17)
				START_ASM3(CF75_17)

				mov[esi + 0xC], ecx
				pop esi

				jmp _addr2

				END_ASM(CF75_17, _addr1, _addr2)
		};
	};
}

// C40150
void _change_read_pointer()
{
	// C40168
	{
		static int _addr1 = 0xC40168;
		static int _addr2 = 0xC40170;
		{
			START_ASM1(CF75_18)
				START_ASM2(CF75_18)
				START_ASM3(CF75_18)

				xor eax, eax
				mov [ecx], eax

				mov ecx, esi
				call edx
				mov ecx, [esp+0xC]
				cmp cx, 0xFFFF
				jne CF75_18_normal
				
			mov eax, [esi]
				mov edx, [eax+0x10]
				lea ecx, [esp+0xC]
				push ecx
				push 4
				mov ecx, esi
				call edx

				CF75_18_normal :
			xor ebx, ebx
				cmp eax, ebx
				jmp _addr2

				END_ASM(CF75_18, _addr1, _addr2)
		};
	};

	// C40172
	{
		static int _addr1 = 0xC40172;
		static int _addr2 = 0xC40177;
		{
			START_ASM1(CF75_19)
				START_ASM2(CF75_19)
				START_ASM3(CF75_19)

				mov eax, [esp+0xC]

#ifdef _STRING_DEBUG
				mov _addr_idx, eax
#endif

				jmp _addr2

				END_ASM(CF75_19, _addr1, _addr2)
		};
	};

	// C40192
	{
		static int _addr1 = 0xC40192;
		static int _addr2 = 0xC401A0;
		static int _addr3 = 0xC401E3;
		{
			START_ASM1(CF75_20)
				START_ASM2(CF75_20)
				START_ASM3(CF75_20)

				mov eax, [esp+0x10]
				cmp eax, [edi+0xC]
				jnb CF75_20_do
				mov esi, eax
				jmp _addr2

				CF75_20_do:
			jmp _addr3

				END_ASM(CF75_20, _addr1, _addr2)
		};
	};
}

// C40290
void _change_read_pointer_ignore()
{
	// C402A4
	{
		static int _addr1 = 0xC402A4;
		static int _addr2 = 0xC402AA;
		{
			START_ASM1(CF75_21)
				START_ASM2(CF75_21)
				START_ASM3(CF75_21)

				mov ecx, esi
				call edx
				mov ecx, [esp+4]
				cmp cx, 0xFFFF
				je CF75_21_our
				test eax, eax
				jmp _addr2

				CF75_21_our:
			mov eax, [esi]
				mov edx, [eax+0x10]
				lea ecx, [esp+4]
				push ecx
				push 4
				mov ecx, esi
				call edx
				test eax, eax
				jmp _addr2

				END_ASM(CF75_21, _addr1, _addr2)
		};
	};
}

// C40710
void _change_write_pointer()
{
	// C40758
	{
		static int _addr1 = 0xC40758;
		static int _addr2 = 0xC4075D;
		{
			START_ASM1(CF75_22)
				START_ASM2(CF75_22)
				START_ASM3(CF75_22)

				mov edx, [esp+8]
#ifdef _STRING_DEBUG
				mov _addr_idx, edx
#endif

				jmp _addr2

				END_ASM(CF75_22, _addr1, _addr2)
		};
	};

	// C4077E
	{
		static int _addr1 = 0xC4077E;
		static int _addr2 = 0xC4078C;
		static unsigned int _ourValue = 0xFFFFFFFF;
		static unsigned int * _ourPtr = &_ourValue;
		{
			START_ASM1(CF75_23)
				START_ASM2(CF75_23)
				START_ASM3(CF75_23)

				lea edx, [esp+4]
				push edi
				push esi
				mov edi, edx
				mov esi, ecx

				mov eax, [edi]
				cmp eax, 0xFFF0
				jg CF75_23_our

				mov eax, [esi]
				mov eax, [eax+0x14]
				push edi
				push 2
				call eax
				pop esi
				pop edi
				jmp _addr2

				CF75_23_our:

			mov eax, [esi]
				mov eax, [eax+0x14]
				mov edx, _ourPtr
				push edx
				push 2
				call eax

				mov eax, [esi]
				mov eax, [eax+0x14]
				push edi
				push 4
				mov ecx, esi
				call eax

				pop esi
				pop edi
				jmp _addr2

				END_ASM(CF75_23, _addr1, _addr2)
		};
	};
}

// Multiple functions.
void _change_calculate_pointer()
{
	// C41A56
	{
		static int _addr1 = 0xC41A56;
		static int _addr2 = 0xC41A61;
		{
			START_ASM1(CF75_24)
				START_ASM2(CF75_24)
				START_ASM3(CF75_24)

				mov eax, [edx+4]
				mov ecx, [esp+0x14]
				mov [ecx], eax

				jmp _addr2

				END_ASM(CF75_24, _addr1, _addr2)
		};
	};

	// C40983
	{
		static int _addr1 = 0xC40983;
		static int _addr2 = 0xC40988;
		{
			START_ASM1(CF75_25)
				START_ASM2(CF75_25)
				START_ASM3(CF75_25)

				mov edx, [eax+0xC]
				push edi

				jmp _addr2

				END_ASM(CF75_25, _addr1, _addr2)
		};
	};

	// C41B8B
	{
		static int _addr1 = 0xC41B8B;
		static int _addr2 = 0xC41B92;
		{
			START_ASM1(CF75_26)
				START_ASM2(CF75_26)
				START_ASM3(CF75_26)

				mov eax, [edx]
				mov [esi+4], eax

				jmp _addr2

				END_ASM(CF75_26, _addr1, _addr2)
		};
	};

	// C41C0C
	{
		static int _addr1 = 0xC41C0C;
		static int _addr2 = 0xC41C15;
		{
			START_ASM1(CF75_27)
				START_ASM2(CF75_27)
				START_ASM3(CF75_27)

				mov ecx, [edx]
				pop esi
				pop edi
				mov [eax+4], ecx

				jmp _addr2

				END_ASM(CF75_27, _addr1, _addr2)
		};
	};

	// C41AD9
	{
		static int _addr1 = 0xC41AD9;
		static int _addr2 = 0xC41AE4;
		{
			START_ASM1(CF75_28)
				START_ASM2(CF75_28)
				START_ASM3(CF75_28)

				mov edx, [ecx]
				mov eax, [esp+0xC]
				mov [esi+4], edx

				jmp _addr2

				END_ASM(CF75_28, _addr1, _addr2)
		};
	};

	// C40ED5
	{
		static int _addr1 = 0xC40ED5;
		static int _addr2 = 0xC40EDC;
		{
			START_ASM1(CF75_51)
				START_ASM2(CF75_51)
				START_ASM3(CF75_51)

				mov eax, [esi+0xC]
				lea ecx, [esi+0xC]

				jmp _addr2

				END_ASM(CF75_51, _addr1, _addr2)
		};
	};
}

void _change_other()
{
	/*{
		static int _addr1 = 0x0;
		static int _addr2 = 0x0;
		{
			START_ASM1(CF75_20)
				START_ASM2(CF75_20)
				START_ASM3(CF75_20)


				jmp _addr2

				END_ASM(CF75_20, _addr1, _addr2)
		};
	};*/
}

void _doCF75()
{
	_change_read();
	_change_write();
	_change_reset();
	_change_read_pointer();
	_change_read_pointer_ignore();
	_change_write_pointer();
	_change_calculate_pointer();
	_change_other();
#ifdef _STRING_DEBUG
	_change_debug();
#endif
}
