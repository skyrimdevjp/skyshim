// _global.skse の注入(Skyrim LE)。
// ゲーム本体は、SWF を読み込んだあと 0x00A60C80 の関数の中で、その SWF に標準の関数(SetPlatform など)を登録する。SKSE 1.7.3 はその +0xB8 に
// 飛び込み(そのとき esi が GFxMovieView*)、同じタイミングで _global.skse を作る(Hooks_Scaleform.cpp の InstallHooks)。ここも同じにする。
// SE 版と違い、メニューの作成関数を包む必要がなく、SWF の最初のフレームから skse が見える(SetPlatform や InitExtensions の中の skse.* も届く)。
#include "inject.h"
#include "../events/events.h"
#include "../game/scaleform.h"
#include "../game/ui.h"

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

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

		// skse.ExtendData / ExtendAlchemyCategories / ForceContainerCategorization で SWF が求めた状態(段階 L5 の拡張データで使う)。
		bool g_extendData = false, g_extendAlchemyCategories = false, g_forceContainerCategorization = false;

		// skse.StoreIndices / LoadIndices の保存先(ゲームの起動中だけ)。
		std::mutex g_indexMutex;
		std::map<std::string, std::vector<SInt32>> g_indices;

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
		void SetString(GFxValue& a_obj, GFxMovieView* a_view, const char* a_name, const char* a_value)
		{
			GFxValue v;
			a_view->CreateString(&v, a_value ? a_value : "");
			a_obj.SetMember(a_name, &v);
		}

		std::string Str(const GFxValue& a_v) { const char* s = a_v.GetString(); return s ? s : ""; }
		double Num(const GFxFunctionHandler::Args& p, UInt32 a_idx, double a_default = 0) { return (a_idx < p.numArgs && p.args[a_idx].IsNumber()) ? p.args[a_idx].GetNumber() : a_default; }

		void AddMessage(const std::string& a_menu, UInt32 a_msg)
		{
			auto* ui = UIManager::GetSingleton();
			if (!ui || a_menu.empty()) return;
			BSFixedString name(a_menu.c_str());
			ui->AddMessage(&name, a_msg, nullptr);
			name.Release();
		}

		// 呼ばれたことを記録するだけの仮の実装。名前ごとに最初の数回だけ出す。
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

			GFxValue plugins;  // 空(skse.plugins.<名前> は undefined になる)
			a_view->CreateObject(&plugins);
			skse.SetMember("plugins", &plugins);

			// skse.Log(text): SWF からのログ。
			AddFn(a_view, skse, "Log", [](GFxFunctionHandler::Args& p) {
				if (g_log && p.numArgs >= 1) g_log("SKSE_JS %s", Str(p.args[0]).c_str());
			});

			// skse.AllowTextInput(enable): 文字入力の許可の数を増減する(キー入力がゲームの操作にならないようにする)。
			AddFn(a_view, skse, "AllowTextInput", [](GFxFunctionHandler::Args& p) {
				auto* im = InputManager::GetSingleton();
				if (!im || p.numArgs < 1) return;
				if (p.args[0].GetBool()) { if (im->allowTextInput != 0xFF) ++im->allowTextInput; }
				else { if (im->allowTextInput != 0) --im->allowTextInput; }
			});

			// skse.GetMappedKey(control, deviceType, contextIdx): 操作名に割り当てられたキーの番号(無ければ -1)。
			AddFn(a_view, skse, "GetMappedKey", [](GFxFunctionHandler::Args& p) {
				if (p.numArgs < 3 || !p.result) return;
				p.result->SetNumber(events::MappedKey(Str(p.args[0]), static_cast<SInt32>(Num(p, 1)), static_cast<SInt32>(Num(p, 2))));
			});

			// skse.StartRemapMode(target): 次に押されたキーを target.EndRemapMode(keyCode) に渡す。
			AddFn(a_view, skse, "StartRemapMode", [](GFxFunctionHandler::Args& p) {
				if (p.numArgs >= 1 && p.args[0].IsObject()) events::StartRemap(p.args[0]);
			});
			// skse.GetLastControl(isKeyDown) / GetLastKeycode(isKeyDown): 最後に押した(真)、または離した(偽)キーの操作名と番号。
			AddFn(a_view, skse, "GetLastControl", [](GFxFunctionHandler::Args& p) {
				if (!p.result) return;
				static std::string s_buf;  // GFxValue の文字列は実体を指すだけなので、呼び出しの間は保持する
				s_buf = events::LastControl(p.numArgs >= 1 && p.args[0].GetBool());
				p.result->SetString(s_buf.c_str());
			});
			AddFn(a_view, skse, "GetLastKeycode", [](GFxFunctionHandler::Args& p) {
				if (p.result) p.result->SetNumber(events::LastKeycode(p.numArgs >= 1 && p.args[0].GetBool()));
			});

			// skse.SetINISetting(name, value) / GetINISetting(name)
			AddFn(a_view, skse, "SetINISetting", [](GFxFunctionHandler::Args& p) {
				if (p.numArgs < 2) return;
				if (auto* s = GetINISetting(Str(p.args[0]).c_str())) s->SetDouble(Num(p, 1));
			});
			AddFn(a_view, skse, "GetINISetting", [](GFxFunctionHandler::Args& p) {
				if (p.numArgs < 1 || !p.result) return;
				p.result->SetUndefined();
				double v = 0;
				if (auto* s = GetINISetting(Str(p.args[0]).c_str()); s && s->GetDouble(&v)) p.result->SetNumber(v);
			});

			// skse.OpenMenu(name) / CloseMenu(name)
			AddFn(a_view, skse, "OpenMenu", [](GFxFunctionHandler::Args& p) { if (p.numArgs >= 1) AddMessage(Str(p.args[0]), kMessage_Open); });
			AddFn(a_view, skse, "CloseMenu", [](GFxFunctionHandler::Args& p) { if (p.numArgs >= 1) AddMessage(Str(p.args[0]), kMessage_Close); });

			// 拡張データなどの要求(段階 L5 で使う)。
			AddFn(a_view, skse, "ExtendData", [](GFxFunctionHandler::Args& p) { if (p.numArgs >= 1) g_extendData = p.args[0].GetBool(); });
			AddFn(a_view, skse, "ExtendAlchemyCategories", [](GFxFunctionHandler::Args& p) { if (p.numArgs >= 1) g_extendAlchemyCategories = p.args[0].GetBool(); });
			AddFn(a_view, skse, "ForceContainerCategorization", [](GFxFunctionHandler::Args& p) { if (p.numArgs >= 1) g_forceContainerCategorization = p.args[0].GetBool(); });

			// skse.SendModEvent(eventName, strArg, numArg, formId): Papyrus の登録先へ送る。4 つ目は送り手の formId(SKSE と同じ)。
			AddFn(a_view, skse, "SendModEvent", [](GFxFunctionHandler::Args& p) {
				if (p.numArgs < 1) return;
				TESForm* sender = nullptr;
				const auto id = static_cast<UInt32>(Num(p, 3));
				if (id) sender = LookupFormByID(id);
				events::SendModEvent(sender, Str(p.args[0]), p.numArgs >= 2 ? Str(p.args[1]) : std::string(), static_cast<float>(Num(p, 2)));
			});

			// skse.StoreIndices(key, array) / LoadIndices(key, array): 配列をそのまま保存し、読み出しでは配列に足す。
			AddFn(a_view, skse, "StoreIndices", [](GFxFunctionHandler::Args& p) {
				if (p.numArgs < 2 || !p.args[1].IsArray()) return;
				std::vector<SInt32> v;
				for (UInt32 i = 0, n = p.args[1].GetArraySize(); i < n; ++i) {
					GFxValue e;
					if (p.args[1].GetElement(i, &e) && e.IsNumber()) v.push_back(static_cast<SInt32>(e.GetNumber()));
				}
				std::lock_guard l(g_indexMutex);
				g_indices[Str(p.args[0])] = std::move(v);
			});
			AddFn(a_view, skse, "LoadIndices", [](GFxFunctionHandler::Args& p) {
				if (p.numArgs < 2 || !p.args[1].IsArray()) return;
				std::vector<SInt32> v;
				{
					std::lock_guard l(g_indexMutex);
					auto it = g_indices.find(Str(p.args[0]));
					if (it != g_indices.end()) v = it->second;
				}
				for (auto i : v) { GFxValue e(static_cast<double>(i)); p.args[1].PushBack(&e); }
			});

			// 残りは段階 L5 以降で実装する(有効化された効果、マップ、MOD の一覧など)。今は呼ばれたことを記録する。
			for (const char* name : { "RequestActivePlayerEffects", "ExtendForm", "RequestActorValues", "GetClipboardData", "SetClipboardData", "GetPlayerSex",
					 "EnableMapMenuMouseWheel", "ShowOnMap", "GetModList" })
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

	bool ExtendDataRequested() { return g_extendData; }
	bool ExtendAlchemyCategoriesRequested() { return g_extendAlchemyCategories; }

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
