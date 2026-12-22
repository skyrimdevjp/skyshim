#include "hook_util.h"
#include "install.h"
#include "patch_report.h"
#include "patch_util.h"
#include "settings.h"

#include "REL/Relocation.h"
#include "RE/Skyrim.h"

#include <cstring>
#include <span>

namespace skyshim::papyrusvm
{
	namespace
	{
		constexpr std::uint8_t kSeGateCall[] = { 0xE8, 0x2C, 0x10, 0xED, 0xFE };
		constexpr std::uint8_t kSeLogCall[] = { 0xE8, 0x38, 0xE4, 0xFD, 0xFF };

		std::uintptr_t g_fnBase{ 0 };
		std::uintptr_t g_gateSite{ 0 };
		std::uintptr_t g_logSite{ 0 };
		bool           g_willApply{ false };

		bool IEquals(const char* a_lhs, const char* a_rhs)
		{
			if (!a_lhs || !a_rhs) return false;
#if defined(_MSC_VER)
			return _stricmp(a_lhs, a_rhs) == 0;
#else
			return strcasecmp(a_lhs, a_rhs) == 0;
#endif
		}

		bool CallAlreadyOnStack(RE::BSScript::Stack* a_stack, const char* a_script, const char* a_function)
		{
			auto* frame = a_stack ? a_stack->top : nullptr;
			if (frame) frame = frame->previousFrame;
			while (frame) {
				const auto fn = frame->owningFunction;
				if (fn && fn.get()) {
					if (IEquals(fn->GetObjectTypeName().c_str(), a_script) && IEquals(fn->GetName().c_str(), a_function)) {
						return true;
					}
				}
				frame = frame->previousFrame;
			}
			return false;
		}

		struct DeepCallGate
		{
			static RE::BSFixedString* Hook(std::uint64_t a_ctx, RE::BSScript::Stack* a_stack, std::uint64_t* a_query)
			{
				if (a_stack && a_stack->frames > 1000 && a_stack->owningTasklet) {
					RE::BSScript::Internal::IFuncCallQuery::CallType callType{};
					RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> typeInfo;
					RE::BSScript::Variable arg0;
					RE::BSScrapArray<RE::BSScript::Variable> args;
					RE::BSFixedString                       funcName;
					a_stack->owningTasklet->GetFunctionCallInfo(callType, typeInfo, funcName, arg0, args);
					if (typeInfo && CallAlreadyOnStack(a_stack, typeInfo->GetName(), funcName.c_str())) {
						*a_query = 0;
					}
				}
				return original(a_ctx, a_stack, a_query);
			}

			static inline decltype(&Hook) original{ nullptr };
		};

		struct DeepCallLog
		{
			static void Hook(RE::BSScript::Stack* a_stack, const char* a_message, std::uint32_t a_unk2, char* a_buf, std::uint32_t a_size)
			{
				static constexpr char kMsg[] =
					"StackFrameOverFlow exception, function call exceeded 1000 call stack limit - returning None";
				if (a_stack && a_stack->frames > 1000) {
					original(a_stack, kMsg, a_unk2, a_buf, a_size);
				} else {
					original(a_stack, a_message, a_unk2, a_buf, a_size);
				}
			}

			static inline decltype(&Hook) original{ nullptr };
		};
	}

	bool RunRecursionFix(LogFn a_log, PatchPhase a_phase)
	{
		if (!Settings::Get().fixRecursionOverflow || !Settings::kVerifiedRecursionPatch) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("recursion", PatchOutcome::Disabled,
					Settings::kVerifiedRecursionPatch ? "ini off" : "unverified (ini true ignored)");
			}
			return true;
		}

		g_fnBase = RELOCATION_ID(98130, 104853).address();
		g_gateSite = g_fnBase + 0x7F;
#if defined(SKYRIM_SUPPORT_AE)
		g_logSite = g_fnBase + (REL::Module::IsAE() ? 0x97A : 0x963);
#else
		g_logSite = g_fnBase + 0x963;
#endif

#if defined(SKYRIM_SUPPORT_AE)
		if (REL::Module::IsAE()) {
			if (a_phase == PatchPhase::Validate) {
				g_willApply = false;
				RecordPatch("recursion", PatchOutcome::Failed, "AE byte signature not verified yet");
			}
			return false;
		}
#endif

		if (a_phase == PatchPhase::Validate) {
			const auto gateSig = std::span<const std::uint8_t>{ kSeGateCall, sizeof(kSeGateCall) };
			const auto logSig = std::span<const std::uint8_t>{ kSeLogCall, sizeof(kSeLogCall) };
			if (!patchutil::ValidateVanillaOrAbort(a_log, "recursion_gate", g_gateSite, gateSig)) {
				g_willApply = false;
				RecordPatch("recursion", PatchOutcome::Failed, "gate site");
				return false;
			}
			if (!patchutil::ValidateVanillaOrAbort(a_log, "recursion_log", g_logSite, logSig)) {
				g_willApply = false;
				RecordPatch("recursion", PatchOutcome::Failed, "log site");
				return false;
			}
			g_willApply = true;
			return true;
		}

		if (!g_willApply) return true;

		auto& tramp = Trampoline();
		patchutil::PushRollback(patchutil::Save(g_gateSite, 5));
		patchutil::PushRollback(patchutil::Save(g_logSite, 5));

		DeepCallGate::original = reinterpret_cast<decltype(DeepCallGate::original)>(
			tramp.write_call<5>(g_gateSite, reinterpret_cast<std::uintptr_t>(&DeepCallGate::Hook)));
		DeepCallLog::original = reinterpret_cast<decltype(DeepCallLog::original)>(
			tramp.write_call<5>(g_logSite, reinterpret_cast<std::uintptr_t>(&DeepCallLog::Hook)));

		RecordPatch("recursion", PatchOutcome::Applied, nullptr);
		if (a_log) a_log("PAPYRUS_VM recursion applied");
		return true;
	}
}