#pragma once
// Skyrim LE の Scaleform(GFx 3.x、32 ビット)の型のうち、Skyshim が使う最小限。参照元は SKSE 1.7.3 の ScaleformCallbacks.h / ScaleformMovie.h / ScaleformAPI.cpp。
#include "types.h"

#include <cstddef>

namespace skyshim::le::game
{
	// ---- Scaleform のヒープ(関数ハンドラなど、Scaleform に渡すオブジェクトはここから取る)----
	class ScaleformHeap
	{
	public:
		virtual void  Fn_00();
		virtual void  Fn_01();
		virtual void  Fn_02();
		virtual void  Fn_03();
		virtual void  Fn_04();
		virtual void  Fn_05();
		virtual void  Fn_06();
		virtual void  Fn_07();
		virtual void  Fn_08();
		virtual void  Fn_09();
		virtual void* Allocate(UInt32 a_size, UInt32 a_unk);  // 0A
		virtual void  Fn_0B();
		virtual void  Free(void* a_ptr);  // 0C
	};
	inline ScaleformHeap* TheScaleformHeap() { return *reinterpret_cast<ScaleformHeap**>(0x01B40E3C); }
	inline void* ScaleformAllocate(std::size_t a_size) { return TheScaleformHeap()->Allocate(static_cast<UInt32>(a_size), 0); }
	inline void  ScaleformFree(void* a_ptr) { if (a_ptr) TheScaleformHeap()->Free(a_ptr); }

	class GFxMovieView;

	// ActionScript の値(16 バイト)。オブジェクトや文字列は、Scaleform が管理する(managed)参照を持つことがあり、破棄時に解放する。
	class GFxValue
	{
	public:
		enum : UInt32
		{
			kType_Undefined = 0, kType_Null, kType_Bool, kType_Number, kType_String, kType_WideString, kType_Object, kType_Array, kType_DisplayObject,
			kTypeFlag_Managed = 1 << 6,
			kMask_Type = 0x8F,
		};

		class ObjectInterface
		{
		public:
			bool   HasMember(void* a_obj, const char* a_name, bool a_isDisplayObj) { return (this->*MemberFn<bool (ObjectInterface::*)(void*, const char*, bool)>(0x00920C50))(a_obj, a_name, a_isDisplayObj); }
			bool   SetMember(void* a_obj, const char* a_name, GFxValue* a_value, bool a_isDisplayObj) { return (this->*MemberFn<bool (ObjectInterface::*)(void*, const char*, GFxValue*, bool)>(0x00920D20))(a_obj, a_name, a_value, a_isDisplayObj); }
			bool   GetMember(void* a_obj, const char* a_name, GFxValue* a_value, bool a_isDisplayObj) { return (this->*MemberFn<bool (ObjectInterface::*)(void*, const char*, GFxValue*, bool)>(0x00923960))(a_obj, a_name, a_value, a_isDisplayObj); }
			bool   Invoke(void* a_obj, GFxValue* a_result, const char* a_name, GFxValue* a_args, UInt32 a_numArgs, bool a_isDisplayObj) { return (this->*MemberFn<bool (ObjectInterface::*)(void*, GFxValue*, const char*, GFxValue*, UInt32, bool)>(0x00922ED0))(a_obj, a_result, a_name, a_args, a_numArgs, a_isDisplayObj); }
			bool   PushBack(void* a_obj, GFxValue* a_value) { return (this->*MemberFn<bool (ObjectInterface::*)(void*, GFxValue*)>(0x00920EF0))(a_obj, a_value); }
			UInt32 GetArraySize(void* a_obj) { return (this->*MemberFn<UInt32 (ObjectInterface::*)(void*)>(0x00920E80))(a_obj); }
			bool   GetElement(void* a_obj, UInt32 a_index, GFxValue* a_value) { return (this->*MemberFn<bool (ObjectInterface::*)(void*, UInt32, GFxValue*)>(0x00923AD0))(a_obj, a_index, a_value); }
			void   AddManaged(GFxValue* a_value, void* a_obj) { (this->*MemberFn<void (ObjectInterface::*)(GFxValue*, void*)>(0x00921DA0))(a_value, a_obj); }
			void   ReleaseManaged(GFxValue* a_value, void* a_obj) { (this->*MemberFn<void (ObjectInterface::*)(GFxValue*, void*)>(0x00922660))(a_value, a_obj); }
		};

		ObjectInterface* objectInterface = nullptr;  // 00
		UInt32           type = kType_Undefined;     // 04
		union Data
		{
			double          number;
			bool            boolean;
			const char*     string;
			const char**    managedString;
			const wchar_t*  wideString;
			void*           obj;
		} data{};                                    // 08

		GFxValue() = default;
		explicit GFxValue(double a_v) { type = kType_Number; data.number = a_v; }
		explicit GFxValue(bool a_v) { type = kType_Bool; data.boolean = a_v; }
		explicit GFxValue(const char* a_v) { type = kType_String; data.string = a_v; }
		~GFxValue() { CleanManaged(); }
		GFxValue(const GFxValue&) = delete;
		GFxValue& operator=(const GFxValue&) = delete;

		UInt32 GetType() const { return type & kMask_Type; }
		bool   IsManaged() const { return (type & kTypeFlag_Managed) != 0; }
		bool   IsUndefined() const { return GetType() == kType_Undefined; }
		bool   IsNumber() const { return GetType() == kType_Number; }
		bool   IsBool() const { return GetType() == kType_Bool; }
		bool   IsString() const { return GetType() == kType_String; }
		bool   IsObject() const { return GetType() == kType_Object; }
		bool   IsArray() const { return GetType() == kType_Array; }
		bool   IsDisplayObject() const { return GetType() == kType_DisplayObject; }

		double      GetNumber() const { return IsNumber() ? data.number : (IsBool() ? (data.boolean ? 1.0 : 0.0) : 0.0); }
		bool        GetBool() const { return IsBool() ? data.boolean : (IsNumber() ? data.number != 0.0 : false); }
		const char* GetString() const { return IsString() ? (IsManaged() ? *data.managedString : data.string) : nullptr; }

		void CleanManaged()
		{
			if (IsManaged() && objectInterface) {
				objectInterface->ReleaseManaged(this, data.obj);
				objectInterface = nullptr;
				type = kType_Undefined;
			}
		}
		// 別の値の複製を持つ(Scaleform が管理する参照なら、参照を増やす)。
		void CopyFrom(const GFxValue& a_src)
		{
			if (&a_src == this) return;
			CleanManaged();
			objectInterface = a_src.objectInterface;
			type = a_src.type;
			data = a_src.data;
			if (IsManaged() && objectInterface) objectInterface->AddManaged(this, data.obj);
		}
		// 別の値を引き取る(元は Undefined になる。参照の数は変わらない)。
		void TakeFrom(GFxValue& a_src)
		{
			if (&a_src == this) return;
			CleanManaged();
			objectInterface = a_src.objectInterface;
			type = a_src.type;
			data = a_src.data;
			a_src.objectInterface = nullptr;
			a_src.type = kType_Undefined;
		}
		void SetUndefined() { CleanManaged(); type = kType_Undefined; }
		void SetBool(bool a_v) { CleanManaged(); type = kType_Bool; data.boolean = a_v; }
		void SetNumber(double a_v) { CleanManaged(); type = kType_Number; data.number = a_v; }
		void SetString(const char* a_v) { CleanManaged(); type = kType_String; data.string = a_v; }  // 文字列の実体は呼び出し側が保持する

		bool   HasMember(const char* a_name) { return objectInterface && objectInterface->HasMember(data.obj, a_name, IsDisplayObject()); }
		bool   SetMember(const char* a_name, GFxValue* a_value) { return objectInterface && objectInterface->SetMember(data.obj, a_name, a_value, IsDisplayObject()); }
		bool   GetMember(const char* a_name, GFxValue* a_value) { return objectInterface && objectInterface->GetMember(data.obj, a_name, a_value, IsDisplayObject()); }
		bool   Invoke(const char* a_name, GFxValue* a_result, GFxValue* a_args, UInt32 a_numArgs) { return objectInterface && objectInterface->Invoke(data.obj, a_result, a_name, a_args, a_numArgs, IsDisplayObject()); }
		bool   PushBack(GFxValue* a_value) { return objectInterface && objectInterface->PushBack(data.obj, a_value); }
		UInt32 GetArraySize() { return objectInterface ? objectInterface->GetArraySize(data.obj) : 0; }
		bool   GetElement(UInt32 a_index, GFxValue* a_value) { return objectInterface && objectInterface->GetElement(data.obj, a_index, a_value); }
	};
	static_assert(sizeof(GFxValue) == 0x10);

	// ActionScript から呼ばれる関数の受け口(GRefCountBase 由来: vtable のあとに参照カウント)。
	class GFxFunctionHandler
	{
	public:
		struct Args
		{
			GFxValue*     result;   // 00
			GFxMovieView* movie;    // 04
			GFxValue*     thisObj;  // 08
			GFxValue*     unk0C;    // 0C
			GFxValue*     args;     // 10
			UInt32        numArgs;  // 14
			void*         refCon;   // 18
		};

		virtual ~GFxFunctionHandler() {}
		virtual void Invoke(Args* a_args) = 0;

		volatile SInt32 refCount = 1;  // 04

		static void* operator new(std::size_t a_size) { return ScaleformAllocate(a_size); }
		static void  operator delete(void* a_ptr) { ScaleformFree(a_ptr); }
	};

	// SWF の再生(メニュー 1 つ分)。仮想関数の並びは SKSE の ScaleformMovie.h のとおり。
	class GFxMovieView
	{
	public:
		virtual ~GFxMovieView();
		virtual UInt32 Unk_01();
		virtual UInt32 Unk_02();
		virtual UInt32 Unk_03();
		virtual void   GotoFrame(UInt32 a_idx);
		virtual bool   GotoLabeledFrame(const char* a_label, UInt32 a_unk);
		virtual void   SetPause(UInt32 a_pause);
		virtual UInt32 GetPause();
		virtual void   Unk_08(UInt32);
		virtual UInt32 Unk_09();
		virtual bool   Unk_0A();
		virtual void   CreateString(GFxValue* a_value, const char* a_str);
		virtual void   CreateWideString(GFxValue* a_value, const wchar_t* a_str);
		virtual void   CreateObject(GFxValue* a_value, const char* a_className = nullptr, GFxValue* a_args = nullptr, UInt32 a_numArgs = 0);
		virtual void   CreateArray(GFxValue* a_value);
		virtual void   CreateFunction(GFxValue* a_value, GFxFunctionHandler* a_callback, void* a_refcon = nullptr);
		virtual void   SetVariable(const char* a_name, GFxValue* a_value, UInt32 a_flags);
		virtual bool   GetVariable(GFxValue* a_value, const char* a_name);
		virtual bool   SetArray(UInt32 a_type, const char* a_name, UInt32 a_offset, void* a_buf, UInt32 a_len, UInt32 a_flags);
		virtual bool   ResizeArray(const char* a_name, UInt32 a_len, UInt32 a_flags);
		virtual UInt32 GetArrayLen(const char* a_name);
		virtual bool   GetArray(UInt32 a_type, const char* a_name, UInt32 a_offset, void* a_buf, UInt32 a_len);
		// 22 番目は可変長の引数の Invoke(name, result, fmt, ...)(0x00971E30。this もスタックで受け取る)。
		// 23 番目が配列の引数の Invoke(0x00972F70)。SKSE は同じ名前の 2 つを宣言し、MSVC が同じ名前の仮想関数を逆の順に並べるので
		// 23 番目になる。ここでは名前を分けて番号を明示する(片方だけ宣言して 22 番目を呼び、NewGame で落ちた。docs\PROBLEMS.md の問題 57)。
		virtual bool   InvokeFormat(const char* a_name, GFxValue* a_result, const char* a_fmt, ...);  // 22
		virtual bool   Invoke(const char* a_name, GFxValue* a_result, GFxValue* a_args, UInt32 a_numArgs);  // 23
	};
}
