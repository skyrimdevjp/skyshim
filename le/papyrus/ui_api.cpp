// Papyrus の UI.*(SKSE の PapyrusUI.cpp 相当。Skyrim LE)。SE 版の src/papyrus/ui_api.cpp と同じ構成。
// 画面(Scaleform)を変える処理(Set*、Invoke*)はメインスレッドへ渡す。読む処理(Get*、IsMenuOpen)はその場で行う(SKSE と同じ)。
#include "register.h"
#include "native.h"
#include "../game/ui.h"
#include "../mainthread.h"
#include "../engine.h"

#include <cstdio>
#include <string>
#include <vector>

namespace skyshim::le::papyrus
{
	namespace
	{
		GFxMovieView* Movie(const std::string& a_menu)
		{
			auto* mm = MenuManager::GetSingleton();
			if (!mm || a_menu.empty()) return nullptr;
			BSFixedString name(a_menu.c_str());
			auto* view = mm->GetMovieView(&name);
			name.Release();
			return view;
		}

		bool IsMenuOpen(StaticFunctionTag*, std::string a_menu)
		{
			auto* mm = MenuManager::GetSingleton();
			if (!mm || a_menu.empty()) return false;
			BSFixedString name(a_menu.c_str());
			const bool open = mm->IsMenuOpen(&name);
			name.Release();
			return open;
		}

		bool IsTextInputEnabled(StaticFunctionTag*)
		{
			auto* im = InputManager::GetSingleton();
			return im && im->allowTextInput > 0;
		}

		void SetNumber(const std::string& a_menu, const std::string& a_target, double a_value)
		{
			mainthread::Post([a_menu, a_target, a_value] {
				if (auto* mv = Movie(a_menu)) { GFxValue v(a_value); mv->SetVariable(a_target.c_str(), &v, 1); }
			});
		}
		void SetInt(StaticFunctionTag*, std::string a_menu, std::string a_target, SInt32 a_value) { SetNumber(a_menu, a_target, a_value); }
		void SetFloat(StaticFunctionTag*, std::string a_menu, std::string a_target, float a_value) { SetNumber(a_menu, a_target, a_value); }
		void SetBool(StaticFunctionTag*, std::string a_menu, std::string a_target, bool a_value)
		{
			mainthread::Post([a_menu, a_target, a_value] {
				if (auto* mv = Movie(a_menu)) { GFxValue v(a_value); mv->SetVariable(a_target.c_str(), &v, 1); }
			});
		}
		void SetString(StaticFunctionTag*, std::string a_menu, std::string a_target, std::string a_value)
		{
			mainthread::Post([a_menu, a_target, a_value] {
				if (auto* mv = Movie(a_menu)) { GFxValue v(a_value.c_str()); mv->SetVariable(a_target.c_str(), &v, 1); }
			});
		}

		SInt32 GetInt(StaticFunctionTag*, std::string a_menu, std::string a_target)
		{
			GFxValue v;
			auto* mv = Movie(a_menu);
			return (mv && mv->GetVariable(&v, a_target.c_str()) && v.IsNumber()) ? static_cast<SInt32>(v.GetNumber()) : 0;
		}
		float GetFloat(StaticFunctionTag*, std::string a_menu, std::string a_target)
		{
			GFxValue v;
			auto* mv = Movie(a_menu);
			return (mv && mv->GetVariable(&v, a_target.c_str()) && v.IsNumber()) ? static_cast<float>(v.GetNumber()) : 0.0f;
		}
		bool GetBool(StaticFunctionTag*, std::string a_menu, std::string a_target)
		{
			GFxValue v;
			auto* mv = Movie(a_menu);
			return mv && mv->GetVariable(&v, a_target.c_str()) && v.GetBool();
		}
		std::string GetString(StaticFunctionTag*, std::string a_menu, std::string a_target)
		{
			GFxValue v;
			auto* mv = Movie(a_menu);
			return (mv && mv->GetVariable(&v, a_target.c_str()) && v.GetString()) ? std::string(v.GetString()) : std::string();
		}

		// 診断: Papyrus から画面への呼び出しが、どのメニューのどの関数へ、何個の引数で届いたか(最初の 40 件だけ)。
		void TraceInvoke(const std::string& a_menu, const std::string& a_target, std::size_t a_argc, bool a_movie, bool a_result)
		{
			if (!engine::Diag()) return;
			static int s_count = 0;
			if (s_count++ >= 40) return;
			engine::Log("PAPYRUS_CALL UI_INVOKE menu=%s target=%s argc=%u movie=%d result=%d", a_menu.c_str(), a_target.c_str(), static_cast<unsigned>(a_argc), a_movie ? 1 : 0, a_result ? 1 : 0);
		}

		// 呼ぶ前の記録(診断のときだけ)。ActionScript の中で落ちたとき、どのメニューのどの関数だったかを残す。
		void TraceBegin(const std::string& a_menu, const std::string& a_target, const void* a_movie)
		{
			if (!engine::Diag()) return;
			static int s_count = 0;
			if (s_count++ >= 400) return;
			engine::Log("UI_INVOKE_BEGIN menu=%s target=%s movie=%p", a_menu.c_str(), a_target.c_str(), a_movie);
		}

		// 切り分け用: nouiinvoke.txt があれば、Papyrus からの画面の関数の呼び出し(UI.Invoke*)を行わない(失敗として返す)。
		bool InvokeOff()
		{
			static const bool s_off = [] {
				const bool off = engine::SwitchOff(L"nouiinvoke.txt", L"SKYSHIM_NO_UI_INVOKE");
				if (off) engine::Log("UI_INVOKE=off (nouiinvoke.txt): UI.Invoke* calls are skipped");
				return off;
			}();
			return s_off;
		}

		// 数値の引数。
		void InvokeNumbers(std::string a_menu, std::string a_target, std::vector<double> a_args)
		{
			mainthread::Post([m = std::move(a_menu), t = std::move(a_target), args = std::move(a_args)] {
				auto* mv = Movie(m);
				std::vector<GFxValue> values(args.size());
				for (std::size_t i = 0; i < args.size(); ++i) values[i].SetNumber(args[i]);
				TraceBegin(m, t, mv);
				const bool ok = mv && !InvokeOff() && mv->Invoke(t.c_str(), nullptr, values.empty() ? nullptr : values.data(), static_cast<UInt32>(values.size()));
				TraceInvoke(m, t, values.size(), mv != nullptr, ok);
			});
		}
		// 文字列の引数(GFxValue は文字列の実体を指すだけなので、処理が終わるまで std::string を持っておく)。
		void InvokeStrings(std::string a_menu, std::string a_target, std::vector<std::string> a_args)
		{
			mainthread::Post([m = std::move(a_menu), t = std::move(a_target), args = std::move(a_args)] {
				auto* mv = Movie(m);
				std::vector<GFxValue> values(args.size());
				for (std::size_t i = 0; i < args.size(); ++i) values[i].SetString(args[i].c_str());
				TraceBegin(m, t, mv);
				const bool ok = mv && !InvokeOff() && mv->Invoke(t.c_str(), nullptr, values.empty() ? nullptr : values.data(), static_cast<UInt32>(values.size()));
				TraceInvoke(m, t, values.size(), mv != nullptr, ok);
			});
		}

		void Invoke(StaticFunctionTag*, std::string a_menu, std::string a_target) { InvokeNumbers(a_menu, a_target, {}); }
		void InvokeBool(StaticFunctionTag*, std::string a_menu, std::string a_target, bool a_arg)
		{
			mainthread::Post([a_menu, a_target, a_arg] {
				auto* mv = Movie(a_menu);
				GFxValue v(a_arg);
				TraceBegin(a_menu, a_target, mv);
				const bool ok = mv && !InvokeOff() && mv->Invoke(a_target.c_str(), nullptr, &v, 1);
				TraceInvoke(a_menu, a_target, 1, mv != nullptr, ok);
			});
		}
		void InvokeInt(StaticFunctionTag*, std::string a_menu, std::string a_target, SInt32 a_arg) { InvokeNumbers(a_menu, a_target, { static_cast<double>(a_arg) }); }
		void InvokeFloat(StaticFunctionTag*, std::string a_menu, std::string a_target, float a_arg) { InvokeNumbers(a_menu, a_target, { static_cast<double>(a_arg) }); }
		void InvokeString(StaticFunctionTag*, std::string a_menu, std::string a_target, std::string a_arg) { InvokeStrings(a_menu, a_target, { a_arg }); }
		// 配列は、要素を 1 つずつ ActionScript の引数にする(SKSE と同じ)。
		void InvokeIntA(StaticFunctionTag*, std::string a_menu, std::string a_target, std::vector<SInt32> a_args)
		{
			std::vector<double> v(a_args.begin(), a_args.end());
			InvokeNumbers(a_menu, a_target, std::move(v));
		}
		void InvokeFloatA(StaticFunctionTag*, std::string a_menu, std::string a_target, std::vector<float> a_args)
		{
			std::vector<double> v(a_args.begin(), a_args.end());
			InvokeNumbers(a_menu, a_target, std::move(v));
		}
		void InvokeBoolA(StaticFunctionTag*, std::string a_menu, std::string a_target, std::vector<bool> a_args)
		{
			mainthread::Post([a_menu, a_target, a_args] {
				auto* mv = Movie(a_menu);
				std::vector<GFxValue> values(a_args.size());
				for (std::size_t i = 0; i < a_args.size(); ++i) values[i].SetBool(a_args[i]);
				TraceBegin(a_menu, a_target, mv);
				const bool ok = mv && !InvokeOff() && mv->Invoke(a_target.c_str(), nullptr, values.empty() ? nullptr : values.data(), static_cast<UInt32>(values.size()));
				TraceInvoke(a_menu, a_target, values.size(), mv != nullptr, ok);
			});
		}
		void InvokeStringA(StaticFunctionTag*, std::string a_menu, std::string a_target, std::vector<std::string> a_args) { InvokeStrings(a_menu, a_target, std::move(a_args)); }
	}

	void RegisterUI(VMClassRegistry* a_registry)
	{
		Register(a_registry, "UI", "IsMenuOpen", IsMenuOpen);
		Register(a_registry, "UI", "IsTextInputEnabled", IsTextInputEnabled);
		Register(a_registry, "UI", "SetInt", SetInt);
		Register(a_registry, "UI", "SetFloat", SetFloat);
		Register(a_registry, "UI", "SetBool", SetBool);
		Register(a_registry, "UI", "SetString", SetString);
		Register(a_registry, "UI", "GetInt", GetInt);
		Register(a_registry, "UI", "GetFloat", GetFloat);
		Register(a_registry, "UI", "GetBool", GetBool);
		Register(a_registry, "UI", "GetString", GetString);
		Register(a_registry, "UI", "Invoke", Invoke);
		Register(a_registry, "UI", "InvokeBool", InvokeBool);
		Register(a_registry, "UI", "InvokeInt", InvokeInt);
		Register(a_registry, "UI", "InvokeFloat", InvokeFloat);
		Register(a_registry, "UI", "InvokeString", InvokeString);
		Register(a_registry, "UI", "InvokeIntA", InvokeIntA);
		Register(a_registry, "UI", "InvokeFloatA", InvokeFloatA);
		Register(a_registry, "UI", "InvokeBoolA", InvokeBoolA);
		Register(a_registry, "UI", "InvokeStringA", InvokeStringA);
	}
}
