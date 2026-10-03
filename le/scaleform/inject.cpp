// _global.skse の注入(Skyrim LE)。
// ゲーム本体は、SWF を読み込んだあと 0x00A60C80 の関数の中で、その SWF に標準の関数(SetPlatform など)を登録する。SKSE 1.7.3 はその +0xB8 に
// 飛び込み(そのとき esi が GFxMovieView*)、同じタイミングで _global.skse を作る(Hooks_Scaleform.cpp の InstallHooks)。ここも同じにする。
// SE 版と違い、メニューの作成関数を包む必要がなく、SWF の最初のフレームから skse が見える(SetPlatform や InitExtensions の中の skse.* も届く)。
#include "inject.h"
#include "../game/scaleform.h"

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>

namespace skyshim::le::scaleform
{
	using namespace skyshim::le::game;

	namespace
	{
		using LogFn = void (*)(const char*, ...);
		LogFn g_log = nullptr;

		constexpr std::uintptr_t kHookBase = 0x00A60C80;
		constexpr std::uintptr_t kHookSite = kHookBase + 0xB8;   // ここの 6 バイトを jmp + nop で置き換える
		constexpr std::uintptr_t kHookReturn = kHookBase + 0xBE; // 置き換えた命令のあとに戻る
		std::uintptr_t g_return = kHookReturn;

		// 置き換える元の命令: mov edx,[edx+6Ch] / push eax / mov ecx,esi
		constexpr unsigned char kOriginalBytes[6] = { 0x8B, 0x52, 0x6C, 0x50, 0x8B, 0xCE };

		// ActionScript の関数の受け口(C++ のラムダを呼ぶ)。Scaleform のヒープに置き、解放しない(SKSE と同じ)。
		class FnHandler : public GFxFunctionHandler
		{
		public:
			using Fn = std::function<void(Args&)>;
			explicit FnHandler(Fn a_fn) : fn(std::move(a_fn)) {}
			void Invoke(Args* a_args) override { if (a_args) fn(*a_args); }
			Fn fn;
		};

		void AddFn(GFxMovieView* a_view, GFxValue& a_obj, const char* a_name, FnHandler::Fn a_fn)
		{
			GFxValue fnValue;
			a_view->CreateFunction(&fnValue, new FnHandler(std::move(a_fn)));
			a_obj.SetMember(a_name, &fnValue);
		}

		void SetNumber(GFxValue& a_obj, const char* a_name, double a_value) { GFxValue v(a_value); a_obj.SetMember(a_name, &v); }

		const char* Str(const GFxValue& a_v) { const char* s = a_v.GetString(); return s ? s : ""; }

		// 呼ばれたことを記録するだけの仮の実装(SE 版の初期と同じ)。名前ごとに最初の 1 回だけ出す。
		void AddStub(GFxMovieView* a_view, GFxValue& a_obj, const char* a_name)
		{
			std::string name = a_name;
			AddFn(a_view, a_obj, a_name, [name](GFxFunctionHandler::Args&) {
				static int count = 0;
				if (g_log && count++ < 40) g_log("SKSE_JS_STUB_CALLED %s", name.c_str());
			});
		}

		// SWF ごとに 1 回、_global.skse を作る。SKSE の InstallHooks と同じ。
		void __stdcall InstallHooks(GFxMovieView* a_view)
		{
			if (!a_view) return;
			GFxValue globals;
			if (!a_view->GetVariable(&globals, "_global")) { if (g_log) g_log("SKSE_JS_INJECT=FAIL (no _global) view=%p", static_cast<void*>(a_view)); return; }

			GFxValue skse;
			a_view->CreateObject(&skse);

			// 版: SkyUI は releaseIdx を MinSKSERelease と比べる。SE 版と同じ 75 を返す(SKSE 1.7.3 本来の値は 48)。
			GFxValue version;
			a_view->CreateObject(&version);
			SetNumber(version, "major", 1);
			SetNumber(version, "minor", 7);
			SetNumber(version, "beta", 3);
			SetNumber(version, "releaseIdx", 75);
			skse.SetMember("version", &version);

			GFxValue plugins;
			a_view->CreateObject(&plugins);
			skse.SetMember("plugins", &plugins);

			// skse.Log(text): SWF からのログ。
			AddFn(a_view, skse, "Log", [](GFxFunctionHandler::Args& p) {
				if (g_log && p.numArgs >= 1) g_log("SKSE_JS %s", Str(p.args[0]));
			});

			// 残りは、段階 L4 以降で実装する。今は呼ばれたことを記録する。
			for (const char* name : { "AllowTextInput", "GetMappedKey", "StartRemapMode", "GetLastControl", "GetLastKeycode", "SetINISetting", "GetINISetting",
					 "OpenMenu", "CloseMenu", "ExtendData", "ExtendAlchemyCategories", "ForceContainerCategorization", "SendModEvent",
					 "RequestActivePlayerEffects", "ExtendForm", "RequestActorValues", "GetClipboardData", "SetClipboardData", "GetPlayerSex",
					 "EnableMapMenuMouseWheel", "ShowOnMap", "StoreIndices", "LoadIndices", "GetModList", "OpenJournalMenu" })
				AddStub(a_view, skse, name);

			globals.SetMember("skse", &skse);

			static int s_count = 0;
			if (g_log && s_count++ < 12) g_log("SKSE_JS_INJECT=PASS view=%p", static_cast<void*>(a_view));
		}

		// 割り込みの入口。ゲームのレジスタを保存して InstallHooks(stdcall)を呼び、置き換えた 3 命令を実行してから元の場所へ戻る。
		__declspec(naked) void InstallHooks_Entry()
		{
			__asm {
				pushad
				push esi
				call InstallHooks
				popad
				mov edx, [edx + 0x6C]
				push eax
				mov ecx, esi
				jmp dword ptr [g_return]
			}
		}
	}

	bool Install(void (*a_log)(const char*, ...))
	{
		g_log = a_log;
		auto* p = reinterpret_cast<unsigned char*>(kHookSite);
		if (std::memcmp(p, kOriginalBytes, sizeof(kOriginalBytes)) != 0) {
			a_log("SCALEFORM_HOOK=FAIL (bytes at %p: %02X %02X %02X %02X %02X %02X, expected 8B 52 6C 50 8B CE)", p, p[0], p[1], p[2], p[3], p[4], p[5]);
			return false;
		}
		DWORD old;
		if (!VirtualProtect(p, 6, PAGE_EXECUTE_READWRITE, &old)) { a_log("SCALEFORM_HOOK=FAIL VirtualProtect %lu", GetLastError()); return false; }
		p[0] = 0xE9;
		*reinterpret_cast<std::int32_t*>(p + 1) = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&InstallHooks_Entry) - (kHookSite + 5));
		p[5] = 0x90;
		VirtualProtect(p, 6, old, &old);
		FlushInstructionCache(GetCurrentProcess(), p, 6);
		a_log("SCALEFORM_HOOK=PASS site=%p (movie load; _global.skse injected like SKSE)", p);
		return true;
	}
}
