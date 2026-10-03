// Papyrus のネイティブ関数の登録(Skyrim LE)。
// ゲームは起動時に RegisterPapyrusFunctions(VMClassRegistry**)(0x008F9720)で自分の関数を登録する。その呼び出し(0x008D7A40 + 0x98B)に
// 割り込み、元の処理のあとに Skyshim の関数を登録する(SKSE 1.7.3 の Hooks_Papyrus.cpp と同じ場所)。
#include "register.h"
#include "native.h"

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
		SInt32 RightShift(StaticFunctionTag*, SInt32 a_value, SInt32 a_by) { return (a_by < 0 || a_by > 31) ? (a_value < 0 ? -1 : 0) : (a_value >> a_by); }
		SInt32 LogicalAnd(StaticFunctionTag*, SInt32 a, SInt32 b) { return a & b; }
		SInt32 LogicalOr(StaticFunctionTag*, SInt32 a, SInt32 b) { return a | b; }
		SInt32 LogicalXor(StaticFunctionTag*, SInt32 a, SInt32 b) { return a ^ b; }
		SInt32 LogicalNot(StaticFunctionTag*, SInt32 a) { return ~a; }

		// ---- StringUtil(バイト単位。SKSE と同じ)----
		SInt32 StrGetLength(StaticFunctionTag*, BSFixedString a_str) { return a_str.data ? static_cast<SInt32>(std::strlen(a_str.data)) : 0; }
		std::string StrSubstring(StaticFunctionTag*, BSFixedString a_str, SInt32 a_start, SInt32 a_len)
		{
			const std::string s = a_str.data ? a_str.data : "";
			if (a_start < 0 || static_cast<std::size_t>(a_start) > s.size()) return {};
			return a_len < 0 ? s.substr(a_start) : s.substr(a_start, a_len);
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
		}

		void __cdecl Hook(VMClassRegistry** a_registryPtr)
		{
			g_original(a_registryPtr);
			auto* registry = a_registryPtr ? *a_registryPtr : nullptr;
			if (!registry) { if (g_log) g_log("PAPYRUS_NATIVES_REGISTERED=FAIL (no registry)"); return; }
			RegisterAll(registry);
			if (g_log) g_log("PAPYRUS_NATIVES_REGISTERED=PASS registry=%p", static_cast<void*>(registry));
		}
	}

	bool Install(void (*a_log)(const char*, ...))
	{
		g_log = a_log;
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
