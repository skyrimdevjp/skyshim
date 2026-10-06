#pragma once
// Papyrus のネイティブ関数を C++ の関数から作る(SKSE 1.7.3 の NativeFunctionN と同じ働き。可変長テンプレートで 1 つにまとめた)。
//   登録: a_registry->RegisterFunction(new Native<Base, R, Args...>("名前", "クラス", &関数, a_registry));
//   関数の形: R fn(Base* self, Args...)。静的関数は Base = StaticFunctionTag。
#include "../game/vm.h"

#include <cstring>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace skyshim::le::papyrus
{
	using namespace skyshim::le::game;

	// ---- 型 ID ----
	template <class T> UInt32 TypeID(VMClassRegistry*);
	template <> inline UInt32 TypeID<void>(VMClassRegistry*) { return VMValue::kType_None; }
	template <> inline UInt32 TypeID<SInt32>(VMClassRegistry*) { return VMValue::kType_Int; }
	template <> inline UInt32 TypeID<UInt32>(VMClassRegistry*) { return VMValue::kType_Int; }
	template <> inline UInt32 TypeID<float>(VMClassRegistry*) { return VMValue::kType_Float; }
	template <> inline UInt32 TypeID<bool>(VMClassRegistry*) { return VMValue::kType_Bool; }
	template <> inline UInt32 TypeID<BSFixedString>(VMClassRegistry*) { return VMValue::kType_String; }

	// フォームの型 ID: ゲームの VMClassInfo のポインタがそのまま型 ID になる。
	inline UInt32 TypeIDFromFormType(UInt32 a_formType, VMClassRegistry* a_registry)
	{
		VMClassInfo* info = nullptr;
		if (a_registry->GetFormTypeClass(a_formType, &info) && info) {
			info->Release();  // GetFormTypeClass が参照を増やして返す(SKSE と同じ)
			return reinterpret_cast<UInt32>(info);
		}
		return 0;
	}
	template <class T> UInt32 TypeID(VMClassRegistry* a_registry) { return TypeIDFromFormType(T::kTypeID, a_registry); }
	template <> inline UInt32 TypeID<std::string>(VMClassRegistry*) { return VMValue::kType_String; }

	// 配列(Papyrus の int[] など)は std::vector で受け取る。
	template <> inline UInt32 TypeID<std::vector<SInt32>>(VMClassRegistry*) { return VMValue::kType_IntArray; }
	template <> inline UInt32 TypeID<std::vector<float>>(VMClassRegistry*) { return VMValue::kType_FloatArray; }
	template <> inline UInt32 TypeID<std::vector<bool>>(VMClassRegistry*) { return VMValue::kType_BoolArray; }
	template <> inline UInt32 TypeID<std::vector<std::string>>(VMClassRegistry*) { return VMValue::kType_StringArray; }

	template <class T> struct TypeIDOf { static UInt32 Get(VMClassRegistry* a_r) { return TypeID<T>(a_r); } };
	template <class T> struct TypeIDOf<T*> { static UInt32 Get(VMClassRegistry* a_r) { return TypeIDFromFormType(T::kTypeID, a_r); } };

	// ---- 値の取り出し ----
	inline void Unpack(SInt32& a_dst, VMValue* a_src)
	{
		switch (a_src->type) {
		case VMValue::kType_Int: a_dst = a_src->data.i; break;
		case VMValue::kType_Float: a_dst = static_cast<SInt32>(a_src->data.f); break;
		case VMValue::kType_Bool: a_dst = a_src->data.b ? 1 : 0; break;
		default: a_dst = 0; break;
		}
	}
	inline void Unpack(UInt32& a_dst, VMValue* a_src) { SInt32 v; Unpack(v, a_src); a_dst = static_cast<UInt32>(v); }
	inline void Unpack(float& a_dst, VMValue* a_src)
	{
		switch (a_src->type) {
		case VMValue::kType_Int: a_dst = static_cast<float>(a_src->data.i); break;
		case VMValue::kType_Float: a_dst = a_src->data.f; break;
		case VMValue::kType_Bool: a_dst = a_src->data.b ? 1.0f : 0.0f; break;
		default: a_dst = 0.0f; break;
		}
	}
	inline void Unpack(bool& a_dst, VMValue* a_src)
	{
		switch (a_src->type) {
		case VMValue::kType_Int: a_dst = a_src->data.i != 0; break;
		case VMValue::kType_Float: a_dst = a_src->data.f != 0.0f; break;
		case VMValue::kType_Bool: a_dst = a_src->data.b; break;
		default: a_dst = false; break;
		}
	}
	inline void Unpack(BSFixedString& a_dst, VMValue* a_src)
	{
		a_dst.Set(a_src->type == VMValue::kType_String ? a_src->data.str : nullptr);
	}
	inline void Unpack(std::string& a_dst, VMValue* a_src)
	{
		a_dst = (a_src->type == VMValue::kType_String && a_src->data.str) ? a_src->data.str : "";
	}
	// 配列: 要素の VMValue の並び(ArrayData の直後)から 1 つずつ取り出す。
	template <class T>
	void UnpackArray(std::vector<T>& a_dst, VMValue* a_src, UInt32 a_arrayType)
	{
		a_dst.clear();
		if (a_src->type != a_arrayType || !a_src->data.arr) return;
		auto* arr = a_src->data.arr;
		a_dst.reserve(arr->len);
		for (UInt32 i = 0; i < arr->len; ++i) {
			T v{};
			Unpack(v, &arr->GetData()[i]);
			a_dst.push_back(v);
		}
	}
	inline void Unpack(std::vector<SInt32>& a_dst, VMValue* a_src) { UnpackArray(a_dst, a_src, VMValue::kType_IntArray); }
	inline void Unpack(std::vector<float>& a_dst, VMValue* a_src) { UnpackArray(a_dst, a_src, VMValue::kType_FloatArray); }
	inline void Unpack(std::vector<std::string>& a_dst, VMValue* a_src) { UnpackArray(a_dst, a_src, VMValue::kType_StringArray); }
	inline void Unpack(std::vector<bool>& a_dst, VMValue* a_src)
	{
		a_dst.clear();
		if (a_src->type != VMValue::kType_BoolArray || !a_src->data.arr) return;
		for (UInt32 i = 0; i < a_src->data.arr->len; ++i) { bool v = false; Unpack(v, &a_src->data.arr->GetData()[i]); a_dst.push_back(v); }
	}
	// フォーム: 識別子 → ハンドル → 方針で型を確かめて解決する。
	inline void* UnpackHandle(VMValue* a_src, UInt32 a_typeID)
	{
		if (!a_src->IsIdentifier() || !a_src->data.id) return nullptr;
		const UInt64 handle = a_src->data.id->GetHandle();
		auto*        policy = ObjectHandlePolicy();
		if (!policy->IsType(a_typeID, handle)) return nullptr;
		if (!policy->Unk_02(handle)) return nullptr;
		return policy->Resolve(a_typeID, handle);
	}
	template <class T> void Unpack(T*& a_dst, VMValue* a_src) { a_dst = static_cast<T*>(UnpackHandle(a_src, T::kTypeID)); }

	// ---- 値の詰め込み ----
	inline void Pack(VMValue* a_dst, SInt32 a_v, VMClassRegistry*) { a_dst->SetInt(a_v); }
	inline void Pack(VMValue* a_dst, UInt32 a_v, VMClassRegistry*) { a_dst->SetInt(static_cast<SInt32>(a_v)); }
	inline void Pack(VMValue* a_dst, float a_v, VMClassRegistry*) { a_dst->SetFloat(a_v); }
	inline void Pack(VMValue* a_dst, bool a_v, VMClassRegistry*) { a_dst->SetBool(a_v); }
	inline void Pack(VMValue* a_dst, const BSFixedString& a_v, VMClassRegistry*) { a_dst->SetString(a_v.data); }
	inline void Pack(VMValue* a_dst, const std::string& a_v, VMClassRegistry*) { a_dst->SetString(a_v.c_str()); }

	// フォーム: 既存の識別子を探し、無ければ作って結び付ける(SKSE の PackHandle と同じ)。
	inline void PackHandle(VMValue* a_dst, void* a_src, UInt32 a_typeID, VMClassRegistry* a_registry)
	{
		a_dst->SetNone();
		if (!a_src) return;
		VMClassInfo* classInfo = nullptr;
		if (a_registry->GetFormTypeClass(a_typeID, &classInfo) && classInfo) classInfo->Release();
		if (!classInfo) return;

		auto*         policy = a_registry->GetHandlePolicy();
		const UInt64  handle = policy->Create(a_typeID, a_src);
		VMIdentifier* identifier = nullptr;
		if (!a_registry->Unk_1A(handle, classInfo->name.data, &identifier)) {
			if (a_registry->Unk_13(&classInfo->name, &identifier) && identifier) {
				// BindID
				UInt32 unk = 0;
				VMClassInfo* type = identifier->m_type;
				if (type) type->AddRef();
				if (a_registry->Unk_0D(&type->name, &unk)) {
					const UInt64 h = policy->Create(a_typeID, a_src);
					if (policy->IsType(unk, h) || h == policy->GetInvalidHandle()) a_registry->GetObjectBindPolicy()->BindObject(&identifier, h);
				}
				if (type) type->Release();
			}
		}
		if (identifier) {
			VMValue temp;
			temp.SetIdentifierType(classInfo);
			a_dst->CopyFrom(&temp);
			a_dst->SetIdentifier(&identifier);
			if (!identifier->DecrementLock()) identifier->Destroy();
		}
	}
	template <class T> void Pack(VMValue* a_dst, T* a_v, VMClassRegistry* a_registry) { PackHandle(a_dst, a_v, T::kTypeID, a_registry); }

	template <class T> struct IsStatic { static constexpr bool value = false; };
	template <> struct IsStatic<StaticFunctionTag> { static constexpr bool value = true; };

	// 引数の型 T を、C++ の関数に渡すときの型(フォームはポインタ、それ以外は値)。
	template <class T> struct ArgStorage { using type = T; };

	// ---- ネイティブ関数本体 ----
	template <class Base, class R, class... Args>
	class Native : public NativeFunction
	{
	public:
		using Callback = R (*)(Base*, Args...);

		Native(const char* a_fnName, const char* a_className, Callback a_callback, VMClassRegistry* a_registry) :
			NativeFunction(a_fnName, a_className, IsStatic<Base>::value, sizeof...(Args))
		{
			m_callback = reinterpret_cast<void*>(a_callback);
			InitParams(a_registry, std::index_sequence_for<Args...>{});
			m_retnType = TypeIDOf<R>::Get(a_registry);
		}

		virtual bool Run(VMValue* a_baseValue, VMClassRegistry* a_registry, UInt32 a_stackId, VMValue* a_resultValue, VMState* a_state) override
		{
			(void)a_stackId;
			Base* base = nullptr;
			if constexpr (!IsStatic<Base>::value) {
				Unpack(base, a_baseValue);
				if (!base) return false;
			}
			return Call(base, a_registry, a_resultValue, a_state, std::index_sequence_for<Args...>{});
		}

	private:
		template <std::size_t... I>
		void InitParams(VMClassRegistry* a_registry, std::index_sequence<I...>)
		{
			((m_params.data[I].type = TypeIDOf<Args>::Get(a_registry)), ...);
		}

		template <std::size_t... I>
		bool Call(Base* a_base, VMClassRegistry* a_registry, VMValue* a_result, VMState* a_state, std::index_sequence<I...>)
		{
			const UInt32 offset = sizeof...(Args) ? a_state->argList->GetOffset(a_state) : 0;
			std::tuple<Args...> args{};
			(Unpack(std::get<I>(args), a_state->argList->Get(a_state, static_cast<UInt32>(I), offset)), ...);
			auto fn = reinterpret_cast<Callback>(m_callback);
			if constexpr (std::is_void_v<R>) {
				fn(a_base, std::get<I>(args)...);
				a_result->SetNone();
			} else {
				R result = fn(a_base, std::get<I>(args)...);
				Pack(a_result, result, a_registry);
			}
			return true;
		}
	};

	// SKSE 1.7.3 が NoWait を付ける関数(Papyrus*.cpp の SetFunctionFlags)のうち、Skyshim が登録するもの。
	// NoWait の関数は Papyrus のスレッドでその場で実行され、それ以外はゲームのメインスレッドと同期して実行される。
	// ゲームの状態(画面、アクター、フォーム)に触る関数を NoWait にすると、メインスレッドと同時に動いて壊れる
	// (SkyUI の NewGame で UI.GetInt が HUD の画面を描画中に読み、クラッシュした。docs\PROBLEMS.md の問題 57)。
	inline bool NoWaitLikeSKSE(const char* a_className, const char* a_fnName)
	{
		static const char* const kList[][2] = {
			{ "Form", "RegisterForKey" }, { "Form", "RegisterForMenu" }, { "Form", "RegisterForModEvent" }, { "Form", "SendModEvent" },
			{ "Form", "UnregisterForAllKeys" }, { "Form", "UnregisterForAllMenus" }, { "Form", "UnregisterForAllModEvents" },
			{ "Form", "UnregisterForKey" }, { "Form", "UnregisterForMenu" },
			{ "Input", "GetMappedControl" }, { "Input", "GetMappedKey" },
			{ "Math", "LeftShift" }, { "Math", "LogicalAnd" }, { "Math", "LogicalNot" }, { "Math", "LogicalOr" }, { "Math", "LogicalXor" }, { "Math", "RightShift" },
			{ "SKSE", "GetVersion" }, { "SKSE", "GetVersionBeta" }, { "SKSE", "GetVersionMinor" }, { "SKSE", "GetVersionRelease" },
			{ "Spell", "GetEquipType" },
			{ "StringUtil", "GetLength" }, { "StringUtil", "Substring" },
			{ "UI", "InvokeBool" }, { "UI", "InvokeInt" }, { "UI", "InvokeFloat" }, { "UI", "InvokeString" },
			{ "UI", "InvokeBoolA" }, { "UI", "InvokeIntA" }, { "UI", "InvokeFloatA" }, { "UI", "InvokeStringA" }, { "UI", "IsTextInputEnabled" },
			{ "Utility", "GetINIBool" }, { "Utility", "GetINIFloat" }, { "Utility", "GetINIInt" }, { "Utility", "GetINIString" },
		};
		for (const auto& e : kList)
			if (std::strcmp(e[0], a_className) == 0 && std::strcmp(e[1], a_fnName) == 0) return true;
		return false;
	}

	// 登録の省略形。NoWait の有無は SKSE 1.7.3 と同じにする。
	template <class Base, class R, class... Args>
	void Register(VMClassRegistry* a_registry, const char* a_className, const char* a_fnName, R (*a_fn)(Base*, Args...))
	{
		a_registry->RegisterFunction(new Native<Base, R, Args...>(a_fnName, a_className, a_fn, a_registry));
		if (NoWaitLikeSKSE(a_className, a_fnName)) a_registry->SetFunctionFlags(a_className, a_fnName, VMClassRegistry::kFunctionFlag_NoWait);
	}
}
