// Papyrus のネイティブ関数の登録(Skyrim LE)。
// ゲームは起動時に RegisterPapyrusFunctions(VMClassRegistry**)(0x008F9720)で自分の関数を登録する。その呼び出し(0x008D7A40 + 0x98B)に
// 割り込み、元の処理のあとに Skyshim の関数を登録する(SKSE 1.7.3 の Hooks_Papyrus.cpp と同じ場所)。
#include "register.h"
#include "native.h"
#include "../events/events.h"
#include "../game/ui.h"
#include "../plugins/plugin_host.h"

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>

namespace skyshim::le::papyrus
{
	namespace
	{
		using LogFn = void (*)(const char*, ...);
		LogFn g_log = nullptr;

		constexpr std::uintptr_t kHookSite = 0x008D7A40 + 0x098B;  // call RegisterPapyrusFunctions
		constexpr std::uintptr_t kOriginal = 0x008F9720;

		using RegisterPapyrusFunctions_t = void(__cdecl*)(VMClassRegistry**);
		RegisterPapyrusFunctions_t g_original = nullptr;

		// ---- SKSE: SkyUI が存在と版の確認に使う。SE 版と同じ値(release 75)を返す ----
		constexpr SInt32 kVersion = 1, kMinor = 7, kBeta = 3, kRelease = 75;
		SInt32 GetVersion(StaticFunctionTag*) { return kVersion; }
		SInt32 GetVersionMinor(StaticFunctionTag*) { return kMinor; }
		SInt32 GetVersionBeta(StaticFunctionTag*) { return kBeta; }
		SInt32 GetVersionRelease(StaticFunctionTag*) { if (g_log) { static int n = 0; if (n++ < 3) g_log("PAPYRUS_CALL SKSE.GetVersionRelease"); } return kRelease; }
		SInt32 GetScriptVersionRelease(StaticFunctionTag*) { return kRelease; }

		// ---- Form ----
		SInt32 FormGetType(TESForm* a_self) { return a_self ? static_cast<SInt32>(a_self->GetFormType()) : 0; }

		// ---- Math(SKSE の追加)----
		SInt32 LeftShift(StaticFunctionTag*, SInt32 a_value, SInt32 a_by) { return (a_by < 0 || a_by > 31) ? 0 : static_cast<SInt32>(static_cast<UInt32>(a_value) << a_by); }
		// SKSE と同じく符号なし(論理右シフト)。32 以上(と負)は 0。
		SInt32 RightShift(StaticFunctionTag*, SInt32 a_value, SInt32 a_by) { return (a_by < 0 || a_by > 31) ? 0 : static_cast<SInt32>(static_cast<UInt32>(a_value) >> a_by); }
		SInt32 LogicalAnd(StaticFunctionTag*, SInt32 a, SInt32 b) { return a & b; }
		SInt32 LogicalOr(StaticFunctionTag*, SInt32 a, SInt32 b) { return a | b; }
		SInt32 LogicalXor(StaticFunctionTag*, SInt32 a, SInt32 b) { return a ^ b; }
		SInt32 LogicalNot(StaticFunctionTag*, SInt32 a) { return ~a; }

		// ---- Utility(INI 設定)----
		SInt32 GetINIInt(StaticFunctionTag*, std::string a_name) { auto* s = GetINISetting(a_name.c_str()); return (s && s->GetType() == Setting::kType_Integer) ? s->data.s32 : 0; }
		float GetINIFloat(StaticFunctionTag*, std::string a_name) { auto* s = GetINISetting(a_name.c_str()); return (s && s->GetType() == Setting::kType_Float) ? s->data.f32 : 0.0f; }
		bool GetINIBool(StaticFunctionTag*, std::string a_name) { auto* s = GetINISetting(a_name.c_str()); return s && s->GetType() == Setting::kType_Bool && s->data.u8 != 0; }
		std::string GetINIString(StaticFunctionTag*, std::string a_name) { auto* s = GetINISetting(a_name.c_str()); return (s && s->GetType() == Setting::kType_String && s->data.s) ? s->data.s : ""; }

		// ---- Form(イベントの登録。events/events.cpp)----
		void RegisterForModEvent(TESForm* a_self, std::string a_event, std::string a_callback) { events::RegisterModEvent(events::HandleOf(a_self), a_event, a_callback); }
		void UnregisterForModEvent(TESForm* a_self, std::string a_event) { events::UnregisterModEvent(events::HandleOf(a_self), a_event); }
		void UnregisterForAllModEvents(TESForm* a_self) { events::UnregisterAllModEvents(events::HandleOf(a_self)); }
		void SendModEvent(TESForm* a_self, std::string a_event, std::string a_str, float a_num) { events::SendModEvent(a_self, a_event, a_str, a_num); }
		void RegisterForMenu(TESForm* a_self, std::string a_menu) { events::RegisterMenu(events::HandleOf(a_self), a_menu); }
		void UnregisterForMenu(TESForm* a_self, std::string a_menu) { events::UnregisterMenu(events::HandleOf(a_self), a_menu); }
		void UnregisterForAllMenus(TESForm* a_self) { events::UnregisterAllMenus(events::HandleOf(a_self)); }
		void RegisterForKey(TESForm* a_self, SInt32 a_key) { events::RegisterKey(events::HandleOf(a_self), a_key); }
		void UnregisterForKey(TESForm* a_self, SInt32 a_key) { events::UnregisterKey(events::HandleOf(a_self), a_key); }
		void UnregisterForAllKeys(TESForm* a_self) { events::UnregisterAllKeys(events::HandleOf(a_self)); }

		// ---- Input ----
		SInt32 InputGetMappedKey(StaticFunctionTag*, std::string a_control, SInt32 a_device)
		{
			// 装置の指定が 0xFF なら、ゲームパッドの使用中はゲームパッド、それ以外はキーボード、次にマウスの順に探す(SKSE と同じ)。
			if (a_device != 0xFF) return events::MappedKey(a_control, a_device, InputManager::kContext_Gameplay);
			auto* d = TheInputEventDispatcher();
			if (d && d->IsGamepadEnabled()) return events::MappedKey(a_control, kDeviceType_Gamepad, InputManager::kContext_Gameplay);
			const SInt32 key = events::MappedKey(a_control, kDeviceType_Keyboard, InputManager::kContext_Gameplay);
			return key != -1 ? key : events::MappedKey(a_control, kDeviceType_Mouse, InputManager::kContext_Gameplay);
		}
		std::string InputGetMappedControl(StaticFunctionTag*, SInt32 a_keycode) { return events::MappedControl(a_keycode); }

		// ---- StringUtil(バイト単位。SKSE と同じ)----
		SInt32 StrGetLength(StaticFunctionTag*, BSFixedString a_str) { return a_str.data ? static_cast<SInt32>(std::strlen(a_str.data)) : 0; }
		std::string StrSubstring(StaticFunctionTag*, BSFixedString a_str, SInt32 a_start, SInt32 a_len)
		{
			const std::string s = a_str.data ? a_str.data : "";
			if (a_start < 0 || static_cast<std::size_t>(a_start) > s.size()) return {};
			// SKSE と同じく、長さが 0(既定の引数)か負なら末尾まで。
			return a_len <= 0 ? s.substr(a_start) : s.substr(a_start, a_len);
		}

		void RegisterAll(VMClassRegistry* a_registry)
		{
			Register(a_registry, "SKSE", "GetVersion", GetVersion);
			Register(a_registry, "SKSE", "GetVersionMinor", GetVersionMinor);
			Register(a_registry, "SKSE", "GetVersionBeta", GetVersionBeta);
			Register(a_registry, "SKSE", "GetVersionRelease", GetVersionRelease);
			Register(a_registry, "SKSE", "GetScriptVersionRelease", GetScriptVersionRelease);
			Register(a_registry, "Form", "GetType", FormGetType);
			Register(a_registry, "Math", "LeftShift", LeftShift);
			Register(a_registry, "Math", "RightShift", RightShift);
			Register(a_registry, "Math", "LogicalAnd", LogicalAnd);
			Register(a_registry, "Math", "LogicalOr", LogicalOr);
			Register(a_registry, "Math", "LogicalXor", LogicalXor);
			Register(a_registry, "Math", "LogicalNot", LogicalNot);
			Register(a_registry, "StringUtil", "GetLength", StrGetLength);
			Register(a_registry, "StringUtil", "Substring", StrSubstring);
			Register(a_registry, "Utility", "GetINIInt", GetINIInt);
			Register(a_registry, "Utility", "GetINIFloat", GetINIFloat);
			Register(a_registry, "Utility", "GetINIBool", GetINIBool);
			Register(a_registry, "Utility", "GetINIString", GetINIString);
			Register(a_registry, "Form", "RegisterForModEvent", RegisterForModEvent);
			Register(a_registry, "Form", "UnregisterForModEvent", UnregisterForModEvent);
			Register(a_registry, "Form", "UnregisterForAllModEvents", UnregisterForAllModEvents);
			Register(a_registry, "Form", "SendModEvent", SendModEvent);
			Register(a_registry, "Form", "RegisterForMenu", RegisterForMenu);
			Register(a_registry, "Form", "UnregisterForMenu", UnregisterForMenu);
			Register(a_registry, "Form", "UnregisterForAllMenus", UnregisterForAllMenus);
			Register(a_registry, "Form", "RegisterForKey", RegisterForKey);
			Register(a_registry, "Form", "UnregisterForKey", UnregisterForKey);
			Register(a_registry, "Form", "UnregisterForAllKeys", UnregisterForAllKeys);
			Register(a_registry, "Input", "GetMappedKey", InputGetMappedKey);
			Register(a_registry, "Input", "GetMappedControl", InputGetMappedControl);
			RegisterUI(a_registry);
			RegisterEquip(a_registry);
			RegisterSkse(a_registry);
		}

		void __cdecl Hook(VMClassRegistry** a_registryPtr)
		{
			g_original(a_registryPtr);
			auto* registry = a_registryPtr ? *a_registryPtr : nullptr;
			if (!registry) { if (g_log) g_log("PAPYRUS_NATIVES_REGISTERED=FAIL (no registry)"); return; }
			RegisterAll(registry);
			if (g_log) g_log("PAPYRUS_NATIVES_REGISTERED=PASS registry=%p", static_cast<void*>(registry));
			plugins::OnPapyrusRegister(registry);  // SKSE プラグインの Papyrus 関数
		}
	}

	bool Install(void (*a_log)(const char*, ...))
	{
		g_log = a_log;
		InstallSkse(a_log);
		auto* p = reinterpret_cast<unsigned char*>(kHookSite);
		// 期待する形: E8 rel32 で、飛び先が RegisterPapyrusFunctions。違えば、この実行ファイルは想定と違う。
		const auto rel = *reinterpret_cast<std::int32_t*>(p + 1);
		const auto target = kHookSite + 5 + rel;
		if (p[0] != 0xE8 || target != kOriginal) {
			a_log("PAPYRUS_HOOK=FAIL (site %p: byte %02X target %08X, expected E8 -> %08X)", p, p[0], static_cast<unsigned>(target), static_cast<unsigned>(kOriginal));
			return false;
		}
		g_original = reinterpret_cast<RegisterPapyrusFunctions_t>(kOriginal);
		DWORD old;
		if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) { a_log("PAPYRUS_HOOK=FAIL VirtualProtect %lu", GetLastError()); return false; }
		*reinterpret_cast<std::int32_t*>(p + 1) = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&Hook) - (kHookSite + 5));
		VirtualProtect(p, 5, old, &old);
		FlushInstructionCache(GetCurrentProcess(), p, 5);
		a_log("PAPYRUS_HOOK=PASS site=%p original=%08X", p, static_cast<unsigned>(kOriginal));
		return true;
	}
}
