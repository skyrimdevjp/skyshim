// Phase 5: UI Papyrus natives. Writes/invocations run on the main thread (mainthread::Post); reads run on the calling thread.
#include "../engine.h"
#include "../mainthread.h"
#include "../scaleform/custom_menu.h"

#include "RE/Skyrim.h"

#include <string>
#include <vector>

namespace skyshim::papyrus
{
	namespace
	{
		std::string S(const RE::BSFixedString& a_s) { return a_s.data() ? std::string(a_s.c_str()) : std::string(); }

		RE::GPtr<RE::GFxMovieView> Movie(const std::string& a_menu)
		{
			auto* ui = RE::UI::GetSingleton();
			return ui ? ui->GetMovieView(a_menu) : nullptr;
		}

		bool IsMenuOpen(RE::StaticFunctionTag*, RE::BSFixedString a_menu)
		{
			auto* ui = RE::UI::GetSingleton();
			return ui && a_menu.data() && ui->IsMenuOpen(a_menu.c_str());
		}

		bool IsTextInputEnabled(RE::StaticFunctionTag*)
		{
			auto* map = RE::ControlMap::GetSingleton();
			return map && map->textEntryCount > 0;
		}

		void SetNumber(const std::string& a_menu, const std::string& a_target, double a_value)
		{
			mainthread::Post([a_menu, a_target, a_value] {
				if (auto mv = Movie(a_menu)) mv->SetVariable(a_target.c_str(), RE::GFxValue(a_value));
			});
		}

		void SetInt(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, std::int32_t a_value) { SetNumber(S(a_menu), S(a_target), a_value); }
		void SetFloat(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, float a_value) { SetNumber(S(a_menu), S(a_target), a_value); }
		void SetString(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, RE::BSFixedString a_value)
		{
			mainthread::Post([m = S(a_menu), t = S(a_target), v = S(a_value)] {
				if (auto mv = Movie(m)) mv->SetVariable(t.c_str(), RE::GFxValue(v.c_str()));
			});
		}

		std::int32_t GetInt(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target)
		{
			RE::GFxValue v;
			auto mv = Movie(S(a_menu));
			return (mv && mv->GetVariable(&v, S(a_target).c_str()) && v.IsNumber()) ? static_cast<std::int32_t>(v.GetNumber()) : 0;
		}

		std::string GetString(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target)
		{
			RE::GFxValue v;
			auto mv = Movie(S(a_menu));
			return (mv && mv->GetVariable(&v, S(a_target).c_str()) && v.IsString() && v.GetString()) ? std::string(v.GetString()) : std::string();
		}

		// 診断: Papyrus から画面への呼び出し(UI.Invoke*)が、どのメニューのどの関数へ、何個の引数で届いたか(最初の 40 件だけ)。
		void TraceInvoke(const char* a_kind, const std::string& a_menu, const std::string& a_target, std::size_t a_argc, bool a_movie, bool a_result)
		{
			if (!engine::Diag()) return;
			static int s_count = 0;
			if (s_count++ >= 40) return;
			char line[300];
			std::snprintf(line, sizeof(line), "UI_INVOKE %s menu=%s target=%s argc=%zu movie=%d result=%d", a_kind, a_menu.c_str(), a_target.c_str(), a_argc, a_movie ? 1 : 0, a_result ? 1 : 0);
			engine::LogCall(line);
		}

		void InvokeArgs(std::string a_menu, std::string a_target, std::vector<RE::GFxValue> a_args)
		{
			mainthread::Post([m = std::move(a_menu), t = std::move(a_target), args = std::move(a_args)] {
				auto mv = Movie(m);
				const bool ok = mv && mv->Invoke(t.c_str(), nullptr, args.empty() ? nullptr : args.data(), static_cast<std::uint32_t>(args.size()));
				TraceInvoke("values", m, t, args.size(), mv != nullptr, ok);
			});
		}

		// A string GFxValue points at caller memory, so string arguments are kept alive by the task's captured std::string copies.
		void Invoke(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target) { InvokeArgs(S(a_menu), S(a_target), {}); }
		void InvokeBool(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, bool a_arg) { InvokeArgs(S(a_menu), S(a_target), { RE::GFxValue(a_arg) }); }
		void InvokeInt(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, std::int32_t a_arg) { InvokeArgs(S(a_menu), S(a_target), { RE::GFxValue(static_cast<double>(a_arg)) }); }
		void InvokeFloat(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, float a_arg) { InvokeArgs(S(a_menu), S(a_target), { RE::GFxValue(static_cast<double>(a_arg)) }); }

		// Strings: copy into stable storage that outlives the queued task.
		void InvokeStrings(std::string a_menu, std::string a_target, std::vector<std::string> a_strings)
		{
			mainthread::Post([m = std::move(a_menu), t = std::move(a_target), s = std::move(a_strings)] {
				auto mv = Movie(m);
				if (!mv) return;
				std::vector<RE::GFxValue> args;
				args.reserve(s.size());
				for (const auto& str : s) args.emplace_back(str.c_str());
				mv->Invoke(t.c_str(), nullptr, args.empty() ? nullptr : args.data(), static_cast<std::uint32_t>(args.size()));
			});
		}

		void InvokeString(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, RE::BSFixedString a_arg) { InvokeStrings(S(a_menu), S(a_target), { S(a_arg) }); }

		// Array variants pass each element as a separate ActionScript argument (SKSE behaviour).
		void InvokeIntA(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, std::vector<std::int32_t> a_args)
		{
			std::vector<RE::GFxValue> v;
			for (auto a : a_args) v.emplace_back(static_cast<double>(a));
			InvokeArgs(S(a_menu), S(a_target), std::move(v));
		}
		void InvokeFloatA(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, std::vector<float> a_args)
		{
			std::vector<RE::GFxValue> v;
			for (auto a : a_args) v.emplace_back(static_cast<double>(a));
			InvokeArgs(S(a_menu), S(a_target), std::move(v));
		}
		void InvokeStringA(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, std::vector<RE::BSFixedString> a_args)
		{
			std::vector<std::string> v;
			for (auto& a : a_args) v.push_back(S(a));
			InvokeStrings(S(a_menu), S(a_target), std::move(v));
		}
		void InvokeBoolA(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, std::vector<bool> a_args)
		{
			std::vector<RE::GFxValue> v;
			for (bool a : a_args) v.emplace_back(a);
			InvokeArgs(S(a_menu), S(a_target), std::move(v));
		}

		void SetBool(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, bool a_value)
		{
			mainthread::Post([m = S(a_menu), t = S(a_target), a_value] {
				if (auto mv = Movie(m)) mv->SetVariable(t.c_str(), RE::GFxValue(a_value));
			});
		}

		bool GetBool(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target)
		{
			RE::GFxValue v;
			auto mv = Movie(S(a_menu));
			return mv && mv->GetVariable(&v, S(a_target).c_str()) && v.IsBool() && v.GetBool();
		}

		float GetFloat(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target)
		{
			RE::GFxValue v;
			auto mv = Movie(S(a_menu));
			return (mv && mv->GetVariable(&v, S(a_target).c_str()) && v.IsNumber()) ? static_cast<float>(v.GetNumber()) : 0.0f;
		}

		// フォームを、情報を詰めた ActionScript のオブジェクトにして渡す(UIExtensions が、選択メニューなどの対象を渡すのに使う)。
		// オブジェクトはムービーの中で作るので、メインスレッドで作ってから呼ぶ。フォームは ID で持ち、実行のときに引き直す。
		void InvokeForm(RE::StaticFunctionTag*, RE::BSFixedString a_menu, RE::BSFixedString a_target, RE::TESForm* a_form)
		{
			const RE::FormID id = a_form ? a_form->GetFormID() : 0;
			mainthread::Post([m = S(a_menu), t = S(a_target), id] {
				auto mv = Movie(m);
				if (!mv) return;
				RE::GFxValue arg;  // フォームが無いときは null を渡す
				if (auto* form = id != 0 ? RE::TESForm::LookupByID(id) : nullptr) {
					mv->CreateObject(&arg);
					scaleform::FillFormData(mv.get(), arg, form);
				} else {
					arg.SetNull();
				}
				const bool ok = mv->Invoke(t.c_str(), nullptr, &arg, 1);
				TraceInvoke("form", m, t, 1, true, ok);
			});
		}

		// ---- CustomMenu(scaleform\custom_menu.cpp) ----
		void OpenCustomMenu(RE::StaticFunctionTag*, RE::BSFixedString a_swfPath, std::int32_t a_flags)
		{
			scaleform::OpenCustomMenu(S(a_swfPath), static_cast<std::uint32_t>(a_flags));
		}
		void CloseCustomMenu(RE::StaticFunctionTag*) { scaleform::CloseMenu(scaleform::kCustomMenuName); }
	}

	bool RegisterUI(RE::BSScript::IVirtualMachine* a_vm)
	{
		if (!a_vm) return false;
		a_vm->RegisterFunction("IsMenuOpen", "UI", IsMenuOpen);
		a_vm->RegisterFunction("IsTextInputEnabled", "UI", IsTextInputEnabled);
		a_vm->RegisterFunction("SetInt", "UI", SetInt);
		a_vm->RegisterFunction("SetFloat", "UI", SetFloat);
		a_vm->RegisterFunction("SetString", "UI", SetString);
		a_vm->RegisterFunction("GetInt", "UI", GetInt);
		a_vm->RegisterFunction("GetString", "UI", GetString);
		a_vm->RegisterFunction("Invoke", "UI", Invoke);
		a_vm->RegisterFunction("InvokeBool", "UI", InvokeBool);
		a_vm->RegisterFunction("InvokeInt", "UI", InvokeInt);
		a_vm->RegisterFunction("InvokeFloat", "UI", InvokeFloat);
		a_vm->RegisterFunction("InvokeString", "UI", InvokeString);
		a_vm->RegisterFunction("InvokeIntA", "UI", InvokeIntA);
		a_vm->RegisterFunction("InvokeFloatA", "UI", InvokeFloatA);
		a_vm->RegisterFunction("InvokeStringA", "UI", InvokeStringA);
		a_vm->RegisterFunction("InvokeBoolA", "UI", InvokeBoolA);
		a_vm->RegisterFunction("SetBool", "UI", SetBool);
		a_vm->RegisterFunction("GetBool", "UI", GetBool);
		a_vm->RegisterFunction("GetFloat", "UI", GetFloat);
		a_vm->RegisterFunction("InvokeForm", "UI", InvokeForm);
		a_vm->RegisterFunction("OpenCustomMenu", "UI", OpenCustomMenu);
		a_vm->RegisterFunction("CloseCustomMenu", "UI", CloseCustomMenu);
		return true;
	}
}
