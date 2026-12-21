#include "hook_util.h"
#include "papyrusvm.h"
#include "settings.h"

#include "REL/Relocation.h"
#include "RE/Skyrim.h"

#include <cstring>

namespace skyshim::papyrusvm
{
	namespace
	{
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

	bool InstallRecursionFix(LogFn a_log)
	{
		if (!Settings::Get().fixRecursionOverflow) {
			if (a_log) a_log("PAPYRUS_VM recursion=skip (disabled in ini)");
			return false;
		}

		const auto fnBase = RELOCATION_ID(98130, 104853).address();
		auto& tramp = Trampoline();

		DeepCallGate::original = reinterpret_cast<decltype(DeepCallGate::original)>(
			tramp.write_call<5>(fnBase + 0x7F, reinterpret_cast<std::uintptr_t>(&DeepCallGate::Hook)));
#if defined(SKYRIM_SUPPORT_AE)
		DeepCallLog::original = reinterpret_cast<decltype(DeepCallLog::original)>(
			tramp.write_call<5>(fnBase + 0x97A, reinterpret_cast<std::uintptr_t>(&DeepCallLog::Hook)));
#else
		DeepCallLog::original = reinterpret_cast<decltype(DeepCallLog::original)>(
			tramp.write_call<5>(fnBase + 0x963, reinterpret_cast<std::uintptr_t>(&DeepCallLog::Hook)));
#endif

		if (a_log) a_log("PAPYRUS_VM recursion=PASS");
		return true;
	}
}