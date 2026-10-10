// 中継用の po3_Tweaks.dll。ほかの MOD は GetModuleHandle(L"po3_Tweaks") と GetProcAddress("GetFormEditorID") で、
// po3 Tweaks の EditorID の記録を引く。po3 Tweaks を skyshim.dll に内蔵したので、その関数を skyshim.dll へ転送する(po3_Tweaks.def)。
// SKSE プラグインではない(SKSEPlugin_* を持たない)。skyshim.dll と同じフォルダに置き、Skyshim が読み込む(runtime.cpp の InstallPo3Tweaks)。
// .def のコメントは、リンカーが読む文字コードの都合で英字だけにしてある。
#include <windows.h>

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID)
{
	return TRUE;
}
