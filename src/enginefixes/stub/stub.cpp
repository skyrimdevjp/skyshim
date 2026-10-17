// 中身の無い EngineFixes.dll。Community Shaders などは、起動時に LoadLibrary("Data/SKSE/Plugins/EngineFixes.dll") で
// SSE Engine Fixes が入っているかを確かめ、無ければ全部の機能を止める。Skyshim は Engine Fixes を内蔵している(src/enginefixes)ので、
// 読み込めるだけの DLL を Data\SKSE\Plugins に置いて、この確認を通す。SKSE プラグインではない(SKSEPlugin_* を持たない)。
// Skyshim は、内蔵の Engine Fixes が有効なとき、Data\SKSE\Plugins の EngineFixes.dll を SKSE プラグインとして読み込まない。
#include <windows.h>

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID)
{
	return TRUE;
}
