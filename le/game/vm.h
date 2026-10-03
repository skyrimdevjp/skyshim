#pragma once
// Skyrim LE の Papyrus 仮想マシンの型。仮想関数の並びは、SKSE 1.7.3 の PapyrusVM.h / PapyrusNativeFunctions.h の宣言順をそのまま写す
// (番号を数え間違えないため。名前が Unk_xx のものは、用途が分かっていない)。
#include "types.h"

#include <intrin.h>

namespace skyshim::le::game
{
	class VMClassRegistry;
	class VMIdentifier;
	class VMClassInfo;
	class VMValue;

	// イベント(QueueEvent)に渡す引数の詰め込み口。Copy で、ゲームが用意した配列(Output)に値を書く。
	class IFunctionArguments
	{
	public:
		struct Output
		{
			UInt32   unk00;  // 00
			VMValue* data;   // 04
			UInt32   unk08;  // 08
			UInt32   size;   // 0C
			bool     Resize(UInt32 a_len) { return (this->*MemberFn<bool (Output::*)(UInt32)>(0x008C2A70))(a_len); }
			VMValue* Get(UInt32 a_idx) { return a_idx < size ? reinterpret_cast<VMValue*>(reinterpret_cast<std::uintptr_t>(data) + a_idx * 8) : nullptr; }  // VMValue は 8 バイト
		};
		virtual ~IFunctionArguments() {}
		virtual bool Copy(Output* a_dst) = 0;
	};

	// ---- ハンドル(フォームなどのオブジェクトを 64 ビットの値で表す)の方針 ----
	class IObjectHandlePolicy
	{
	public:
		virtual ~IObjectHandlePolicy();
		virtual bool   IsType(UInt32 a_typeID, UInt64 a_handle);
		virtual bool   Unk_02(UInt64 a_handle);  // 有効なオブジェクトか
		virtual UInt64 GetInvalidHandle();
		virtual UInt64 Create(UInt32 a_typeID, void* a_src);
		virtual bool   IsREFR(UInt64 a_handle);
		virtual UInt64 Unk_06(UInt32, UInt32);
		virtual UInt64 Unk_07(UInt32, UInt32);
		virtual void*  Resolve(UInt32 a_typeID, UInt64 a_handle);
		virtual void   AddRef(UInt64 a_handle);
		virtual void   Release(UInt64 a_handle);
		virtual void   GetName(UInt64 a_handle, void* a_outStr);
	};
	inline IObjectHandlePolicy* ObjectHandlePolicy() { return *reinterpret_cast<IObjectHandlePolicy**>(0x01BA7008); }

	class ObjectBindPolicy
	{
	public:
		void BindObject(VMIdentifier** a_identifier, UInt64 a_handle)
		{
			(this->*MemberFn<void (ObjectBindPolicy::*)(VMIdentifier**, UInt64)>(0x00C2BCD0))(a_identifier, a_handle);
		}
	};

	// Papyrus のクラス(スクリプトの型)の情報。
	class VMClassInfo
	{
	public:
		SInt32        refCount;  // 00
		BSFixedString name;      // 04
		VMClassInfo*  parent;    // 08
		UInt32        unk0C, unk10, unk14, numFuncs, funcPtr;  // 0C

		void AddRef() { _InterlockedIncrement(reinterpret_cast<volatile long*>(&refCount)); }
		void Release()
		{
			if (!_InterlockedDecrement(reinterpret_cast<volatile long*>(&refCount))) {
				(this->*MemberFn<void (VMClassInfo::*)()>(0x00C34ED0))();  // Destroy
				FormHeapFree(this);
			}
		}
	};

	// スクリプトのオブジェクト(インスタンス)の識別子。ハンドルを持つ。
	class VMIdentifier
	{
	public:
		enum : SInt32 { kLockBit = static_cast<SInt32>(0x80000000), kFastSpinThreshold = 10000 };

		SInt32          m_refCount;  // 00
		VMClassInfo*    m_type;      // 04
		void*           unk08;       // 08
		void*           unk0C;       // 0C
		volatile UInt64 m_handle;    // 10
		volatile SInt32 m_lock;      // 18

		UInt64 GetHandle();          // ロックを取って m_handle を読む
		void   IncrementLock();      // 参照を増やす(ロック付き)
		SInt32 DecrementLock();      // 参照を減らす。0 を返したら Destroy する
		void   Destroy()
		{
			(this->*MemberFn<void (VMIdentifier::*)()>(0x00C30E90))();
			FormHeapFree(this);
		}

	private:
		SInt32 Lock();
		void   Unlock(SInt32 a_old) { m_lock = a_old; }
	};

	// Papyrus の値(8 バイト)。
	class VMValue
	{
	public:
		enum : UInt32
		{
			kType_None = 0, kType_Identifier = 1, kType_String = 2, kType_Int = 3, kType_Float = 4, kType_Bool = 5,
			kType_Unk0B = 0x0B, kType_ArraysStart = 11, kType_StringArray = 12, kType_IntArray = 13, kType_FloatArray = 14, kType_BoolArray = 15, kType_ArraysEnd = 16,
		};

		struct ArrayData
		{
			volatile SInt32 refCount;  // 00
			UInt32          unk04;     // 04
			UInt32          len;       // 08
			UInt32          unk0C, unk10;  // 0C
			VMValue*        GetData() { return reinterpret_cast<VMValue*>(this + 1); }
		};

		UInt32 type = kType_None;  // 00。0x10 以上は VMClassInfo* で、識別子(奇数は配列)
		union
		{
			SInt32        i;
			UInt32        u;
			float         f;
			bool          b;
			void*         p;
			ArrayData*    arr;
			VMIdentifier* id;
			const char*   str;  // BSFixedString の data
		} data{};

		VMValue() = default;
		~VMValue() { Destroy(); }
		VMValue(const VMValue&) = delete;
		VMValue& operator=(const VMValue&) = delete;

		void Destroy() { (this->*MemberFn<void (VMValue::*)()>(0x00C328E0))(); }
		void CopyFrom(VMValue* a_src) { (this->*MemberFn<void (VMValue::*)(VMValue*)>(0x00C329E0))(a_src); }

		UInt32 GetUnmangledType() const { return type <= 0x0F ? type : ((type & 1) ? kType_Unk0B : kType_Identifier); }
		bool   IsIdentifier() const { return GetUnmangledType() == kType_Identifier; }

		void SetNone() { Destroy(); type = kType_None; data.u = 0; }
		void SetInt(SInt32 a) { Destroy(); type = kType_Int; data.i = a; }
		void SetFloat(float a) { Destroy(); type = kType_Float; data.f = a; }
		void SetBool(bool a) { Destroy(); type = kType_Bool; data.b = a; }
		void SetString(const char* a)
		{
			Destroy();
			type = kType_String;
			reinterpret_cast<BSFixedString*>(&data.str)->Set(a);
		}
		void SetIdentifierType(VMClassInfo* a_class) { Destroy(); type = reinterpret_cast<UInt32>(a_class); data.id = nullptr; }
		void SetIdentifier(VMIdentifier** a_id)
		{
			if (GetUnmangledType() != kType_Identifier) return;
			Destroy();
			if (*a_id) (*a_id)->IncrementLock();
			data.id = *a_id;
		}
	};
	static_assert(sizeof(VMValue) == 8);

	// ネイティブ関数の呼び出しの状態(スタックフレーム)と、引数の並び。
	class VMArgList
	{
	public:
		UInt32   GetOffset(class VMState* a_state) { return (this->*MemberFn<UInt32 (VMArgList::*)(VMState*)>(0x00C3A620))(a_state); }
		VMValue* Get(VMState* a_state, UInt32 a_idx, UInt32 a_offset)
		{
			return (this->*MemberFn<VMValue* (VMArgList::*)(VMState*, UInt32, UInt32)>(0x00C3AC40))(a_state, a_idx, a_offset);
		}
	};

	class VMState
	{
	public:
		VMArgList* argList;  // 00
		UInt32     pad04[(0x1C - 0x04) >> 2];
		UInt32     numArgs;  // 1C
	};

	// ---- VM 本体(クラスの登録簿)----
	class IForEachScriptObjectFunctor;
	class VMClassRegistry
	{
	public:
		enum { kFunctionFlag_NoWait = 0x01 };
		enum { kLogLevel_Info = 0, kLogLevel_Warning, kLogLevel_Error, kLogLevel_Fatal };

		virtual ~VMClassRegistry();
		virtual void Unk_01();
		virtual void PrintToDebugLog(const char* a_text, UInt32 a_stackId, UInt32 a_logLevel);
		virtual void Unk_03();
		virtual void Unk_04();
		virtual void Unk_05();
		virtual void Unk_06();
		virtual void Unk_07();
		virtual void RegisterForm(UInt32 a_typeID, const char* a_papyrusClassName);
		virtual void Unk_09();
		virtual bool GetFormTypeClass(UInt32 a_formType, VMClassInfo** a_outClass);
		virtual void Unk_0B();
		virtual void Unk_0C();
		virtual bool Unk_0D(BSFixedString* a_className, UInt32* a_unk);
		virtual void Unk_0E();
		virtual void Unk_0F();
		virtual void Unk_10();
		virtual void Unk_11();
		virtual void Unk_NewIn16_11();  // 1.6.86 で増えた分(以降の番号が 1 つずれる)
		virtual void Unk_12();
		virtual bool Unk_13(BSFixedString* a_className, VMIdentifier** a_identifier);
		virtual bool CreateArray(VMValue* a_value, UInt32 a_size, VMValue::ArrayData** a_out);
		virtual void Unk_15();
		virtual void RegisterFunction(class IFunction* a_fn);
		virtual void SetFunctionFlagsEx(const char* a_className, UInt32 a_unk, const char* a_fnName, UInt32 a_flags);
		virtual void SetFunctionFlags(const char* a_className, const char* a_fnName, UInt32 a_flags);
		virtual void VisitScripts(UInt64 a_handle, IForEachScriptObjectFunctor* a_functor);
		virtual bool Unk_1A(UInt64 a_handle, const char* a_className, VMIdentifier** a_identifier);
		virtual void Unk_1B();
		virtual void Unk_1C();
		virtual void Unk_1D();
		virtual void Unk_1E();
		virtual void Unk_1F();
		virtual void Unk_20();
		virtual bool ExtractValue(UInt64 a_handle, BSFixedString* a_className, SInt32 a_variableIndex, VMValue* a_out);
		virtual void QueueEvent(UInt64 a_handle, const BSFixedString* a_eventName, IFunctionArguments* a_args);
		virtual void Unk_23();
		virtual void Unk_24();
		virtual void Unk_25();
		virtual void Unk_26();
		virtual void Unk_27();
		virtual void Unk_28();
		virtual void ResumeStack(UInt32 a_stackId, VMValue* a_result);
		virtual void Unk_2A();
		virtual IObjectHandlePolicy* GetHandlePolicy();
		virtual void Unk_2C();
		virtual ObjectBindPolicy* GetObjectBindPolicy();

		void LogError(const char* a_message, UInt32 a_stackId) { PrintToDebugLog(a_message, a_stackId, kLogLevel_Error); }
	};

	class SkyrimVM
	{
	public:
		VMClassRegistry* GetClassRegistry() { return *reinterpret_cast<VMClassRegistry**>(reinterpret_cast<std::uintptr_t>(this) + 0x100); }
	};
	inline SkyrimVM* TheSkyrimVM() { return *reinterpret_cast<SkyrimVM**>(0x012E568C); }
	inline VMClassRegistry* ClassRegistry() { auto* vm = TheSkyrimVM(); return vm ? vm->GetClassRegistry() : nullptr; }

	// ---- ネイティブ関数の基底(仮想関数の並びはゲーム本体の IFunction と一致させる)----
	class IFunction
	{
	public:
		UInt32 refCount = 0;  // 04(BSIntrusiveRefCounted。vtable のあとの 4 バイト。IFunction は 8 バイト)

		virtual ~IFunction() {}
		virtual BSFixedString* GetName() = 0;
		virtual BSFixedString* GetClassName() = 0;
		virtual BSFixedString* GetStr10() = 0;
		virtual UInt32*        GetReturnType(UInt32* a_dst) = 0;
		virtual UInt32         GetNumParams() = 0;
		virtual UInt32*        GetParam(UInt32 a_idx, BSFixedString* a_nameOut, UInt32* a_typeOut) = 0;
		virtual UInt32         GetNumParams2() = 0;
		virtual bool           IsNative() = 0;
		virtual UInt8          GetUnk20() = 0;
		virtual bool           Unk_0A() = 0;
		virtual UInt32         Unk_0B() = 0;
		virtual UInt32         GetUnk24() = 0;
		virtual BSFixedString* GetStr28() = 0;
		virtual void           Unk_0E(UInt32 a_unk) = 0;
		virtual UInt32         Invoke(UInt32 a_unk0, UInt32 a_unk1, VMClassRegistry* a_registry, UInt32 a_unk3) = 0;
		virtual BSFixedString* Unk_10() = 0;
		virtual bool           Unk_11(UInt32 a_unk0, UInt32* a_unk1) = 0;
		virtual bool           Unk_12(UInt32 a_idx, UInt32 a_out) = 0;
		virtual UInt8          GetUnk21() = 0;
		virtual void           SetUnk21(UInt8 a_arg) = 0;
		virtual bool           HasCallback() = 0;
		virtual bool           Run(VMValue* a_baseValue, VMClassRegistry* a_registry, UInt32 a_stackId, VMValue* a_resultValue, VMState* a_state) = 0;
	};

	// ゲーム本体の NativeFunctionBase と同じ配置(0x2C バイト)。実装の多くはゲーム本体の関数に任せる。
	class NativeFunctionBase : public IFunction
	{
	public:
		struct ParameterInfo
		{
			struct Entry
			{
				BSFixedString name;  // 00
				UInt32        type;  // 04(VMValue::type と同じ。識別子は VMClassInfo*)
			};
			Entry* data;       // 00
			UInt16 numParams;  // 04
			UInt16 unk06;      // 06
		};

		virtual ~NativeFunctionBase() {}
		virtual BSFixedString* GetName() override { return &m_fnName; }
		virtual BSFixedString* GetClassName() override { return &m_className; }
		virtual BSFixedString* GetStr10() override { return &unk10; }
		virtual UInt32*        GetReturnType(UInt32* a_dst) override { *a_dst = m_retnType; return a_dst; }
		virtual UInt32         GetNumParams() override { return m_params.unk06; }
		virtual UInt32*        GetParam(UInt32 a_idx, BSFixedString* a_nameOut, UInt32* a_typeOut) override
		{
			return (this->*MemberFn<UInt32* (NativeFunctionBase::*)(UInt32, BSFixedString*, UInt32*)>(0x00C46F50))(a_idx, a_nameOut, a_typeOut);
		}
		virtual UInt32         GetNumParams2() override { return m_params.unk06; }
		virtual bool           IsNative() override { return true; }
		virtual UInt8          GetUnk20() override { return unk20; }
		virtual bool           Unk_0A() override { return false; }
		virtual UInt32         Unk_0B() override { return 0; }
		virtual UInt32         GetUnk24() override { return unk24; }
		virtual BSFixedString* GetStr28() override { return &unk28; }
		virtual void           Unk_0E(UInt32) override {}
		virtual UInt32         Invoke(UInt32 a_unk0, UInt32 a_unk1, VMClassRegistry* a_registry, UInt32 a_unk3) override
		{
			return (this->*MemberFn<UInt32 (NativeFunctionBase::*)(UInt32, UInt32, VMClassRegistry*, UInt32)>(0x00C46CB0))(a_unk0, a_unk1, a_registry, a_unk3);
		}
		virtual BSFixedString* Unk_10() override { return (this->*MemberFn<BSFixedString* (NativeFunctionBase::*)()>(0x00C46B10))(); }
		virtual bool           Unk_11(UInt32, UInt32* a_unk1) override { *a_unk1 = 0; return false; }
		virtual bool           Unk_12(UInt32 a_idx, UInt32 a_out) override
		{
			return (this->*MemberFn<bool (NativeFunctionBase::*)(UInt32, UInt32)>(0x00C46F60))(a_idx, a_out);
		}
		virtual UInt8 GetUnk21() override { return unk21; }
		virtual void  SetUnk21(UInt8 a_arg) override { unk21 = a_arg; }

		// ゲームが解放するので、フォームヒープから取る。
		static void* operator new(std::size_t a_size) { return FormHeapAllocate(a_size); }
		static void  operator delete(void* a_ptr) { FormHeapFree(a_ptr); }

		BSFixedString m_fnName;     // 08
		BSFixedString m_className;  // 0C
		BSFixedString unk10;        // 10
		UInt32        m_retnType;   // 14
		ParameterInfo m_params;     // 18
		UInt8         unk20;        // 20
		UInt8         unk21;        // 21
		UInt8         m_isLatent;   // 22
		UInt8         pad23;        // 23
		UInt32        unk24;        // 24
		BSFixedString unk28;        // 28
	};
	static_assert(sizeof(NativeFunctionBase) == 0x2C);

	// ゲーム本体の NativeFunction(0x30 バイト)。構築と破棄はゲーム本体の関数で行う(m_fnName などを埋め、引数の表を確保する)。
	class NativeFunction : public NativeFunctionBase
	{
	public:
		NativeFunction(const char* a_fnName, const char* a_className, bool a_isStatic, UInt32 a_numParams)
		{
			(this->*MemberFn<NativeFunction* (NativeFunction::*)(const char*, const char*, UInt32, UInt32)>(0x00C46C00))(a_fnName, a_className, a_isStatic ? 1u : 0u, a_numParams);
		}
		virtual ~NativeFunction() { (this->*MemberFn<void (NativeFunction::*)()>(0x00C46AD0))(); }
		virtual bool HasCallback() override { return m_callback != nullptr; }

		void* m_callback;  // 2C
	};
	static_assert(sizeof(NativeFunction) == 0x30);

	// 静的関数(オブジェクトに紐づかない関数)の印。
	struct StaticFunctionTag { enum { kTypeID = 0 }; };
}
