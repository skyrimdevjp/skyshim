#ifndef _sk_debug_h
#define _sk_debug_h

#include "plugin.h"

#ifdef _CRASH_DEBUG

#endif

/*typedef void(__stdcall *ClipTextureDimensions_Delegate)(int renderer, int type, int * v14, int * v13, int * v12, int * v11, int * v10, int * v9, int * a1, int * a2);
void WasteVRam()
{
int niRenderManager = *((int*)0x1BA7490);
int niRenderer = *((int*)0x1B913F0);

int a3 = 0;
int a4 = 0;
int type = 28;

int v14 = 0;
int v13 = 0;
int v12 = 0;
int v11 = 0;
int v10 = 0;
int v9 = 0;

ClipTextureDimensions_Delegate fn = (ClipTextureDimensions_Delegate)0xC90AC0;
fn(niRenderer, type, &v14, &v13, &v12, &v11, &v10, &v9, &niRenderer, &type);

type = 0;
int _type = type;

int result = 0;

static int _fnAddr = 0xC91540;
_asm
{
pushad
pushfd

mov ecx, niRenderManager
mov eax, _type
push eax
mov eax, niRenderer
push eax
mov eax, a4
push eax
mov eax, a3
push eax
mov eax, v9
push eax
mov eax, _type
push eax
mov eax, v10
push eax
mov eax, v11
push eax
mov eax, v12
push eax
mov eax, v13
push eax
mov eax, v14
push eax
mov eax, niRenderer
push eax
call _fnAddr
mov result, eax

popfd
popad
}

if (result != 0)
{
_InterlockedIncrement((long*)(result + 4));
}
}*/

/*
Heap memory usage by size:
8.8 % - 36
6.7 % - 88
5.6 % - 16
5.0 % - 32
4.4 % - 360
3.6 % - 12
3.3 % - 24
3.1 % - 148
3.0 % - 20
3.0 % - 188
2.2 % - 28
2.1 % - 132
2.0 % - 72
1.9 % - 44
1.8 % - 40
1.8 % - 68
1.7 % - 60
1.7 % - 64
1.6 % - 96
1.5 % - 52
1.4 % - 56
1.4 % - 48
1.3 % - 100
1.2 % - 644
1.1 % - 84
1.0 % - 92
1.0 % - 136
1.0 % - 688
1.0 % - 652
... other

Heap allocations by count:
16.6 % - 16
14.0 % - 12
11.5 % - 36
7.4 % - 32
7.0 % - 20
6.5 % - 24
3.6 % - 28
3.6 % - 88
3.0 % - 8
2.2 % - 40
2.0 % - 44
1.9 % - 0
1.4 % - 48
1.4 % - 60
1.3 % - 52
1.3 % - 72
1.3 % - 64
1.3 % - 68
1.2 % - 56
1.0 % - 148
0.8 % - 96
0.7 % - 132
0.7 % - 188
0.6 % - 100
0.6 % - 84
0.6 % - 360
0.5 % - 92
0.4 % - 80
... other
*/

#endif
