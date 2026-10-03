#pragma once
// Skyrim LE(1.9.32.0.8、32 ビット)のゲーム本体の型のうち、Skyshim が使う最小限の宣言。
// アドレスと配置の参照元は SKSE 1.7.3 のソース(docs/PROVENANCE.md)。TESV.exe はベース 0x00400000 固定(ASLR 無し)なので、絶対アドレスで書く。
#include <cstddef>
#include <cstdint>

namespace skyshim::le::game
{
	using UInt8 = std::uint8_t;
	using UInt16 = std::uint16_t;
	using UInt32 = std::uint32_t;
	using UInt64 = std::uint64_t;
	using SInt32 = std::int32_t;

	// ゲーム本体のメンバー関数(__thiscall)を、固定アドレスから呼ぶための変換。
	// MSVC の x86 では、単一継承のクラスのメンバー関数ポインタは 4 バイトの生のアドレスなので、共用体で読み替えられる(SKSE の DEFINE_MEMBER_FN と同じ)。
	template <class Fn>
	Fn MemberFn(std::uintptr_t a_addr)
	{
		static_assert(sizeof(Fn) == sizeof(std::uintptr_t), "単一継承のクラスのメンバー関数ポインタ(4 バイト)だけを扱う");
		union { std::uintptr_t addr; Fn fn; } u{};
		u.addr = a_addr;
		return u.fn;
	}

	// 通常の関数(__cdecl)を固定アドレスから呼ぶ。
	template <class Fn>
	Fn FuncAt(std::uintptr_t a_addr) { return reinterpret_cast<Fn>(a_addr); }

	// 型の分からないオブジェクトの __thiscall の関数を呼ぶための、中身のないクラス(this を ecx で渡す)。
	class Dummy {};

	// ---- 配列(ゲームの tArray: 要素の並び、容量、個数)----
	template <class T>
	struct tArray
	{
		T*     entries;   // 00
		UInt32 capacity;  // 04
		UInt32 count;     // 08
	};

	// ---- フォームヒープ(ゲーム本体のメモリ割り当て)----
	// ゲームに渡して、ゲームが解放するオブジェクト(ネイティブ関数の登録など)は、ここから取る。
	class Heap
	{
	public:
		void* Allocate(UInt32 a_size, UInt32 a_alignment, bool a_aligned)
		{
			return (this->*MemberFn<void* (Heap::*)(UInt32, UInt32, bool)>(0x00A48D60))(a_size, a_alignment, a_aligned);
		}
		void Free(void* a_ptr, bool a_aligned) { (this->*MemberFn<void (Heap::*)(void*, bool)>(0x00A487B0))(a_ptr, a_aligned); }
	};
	inline Heap* FormHeap() { return reinterpret_cast<Heap*>(0x01B418B0); }
	inline void* FormHeapAllocate(std::size_t a_size) { return FormHeap()->Allocate(static_cast<UInt32>(a_size), 0, false); }
	inline void  FormHeapFree(void* a_ptr) { if (a_ptr) FormHeap()->Free(a_ptr, false); }

	// ---- 文字列(StringCache::Ref = BSFixedString)----
	// 参照カウント付きの共有文字列。data は、共有の文字列本体を指す(同じ内容なら同じポインタ)。
	struct BSFixedString
	{
		const char* data = nullptr;

		BSFixedString() = default;
		explicit BSFixedString(const char* a_text) { (this->*MemberFn<BSFixedString* (BSFixedString::*)(const char*)>(0x00A511C0))(a_text); }
		void Set(const char* a_text) { (this->*MemberFn<BSFixedString* (BSFixedString::*)(const char*)>(0x00A51210))(a_text); }
		void Release() { (this->*MemberFn<void (BSFixedString::*)()>(0x00A511B0))(); }

		const char* c_str() const { return data ? data : ""; }
	};
	static_assert(sizeof(BSFixedString) == 4);

	// ---- フォーム ----
	enum FormType : UInt8
	{
		kFormType_None = 0,
		kFormType_Spell = 0x16,
		kFormType_Armor = 0x1A,
		kFormType_Weapon = 0x29,
		kFormType_Character = 0x3E,
		kFormType_Shout = 0x77,
		kFormType_EquipSlot = 0x78,
	};

	class TESForm
	{
	public:
		enum { kTypeID = 0 };  // Papyrus のハンドル方針での型 ID。TESForm は特別扱いで 0

		// 仮想関数表の 0x15 番目が GetFormType(SKSE の GameForms.h)。仮想関数は宣言せず、表を直接引く(配置を単純に保つため)。
		UInt32 GetFormType()
		{
			return (this->*MemberFn<UInt32 (TESForm::*)()>(reinterpret_cast<std::uintptr_t>(vtbl[0x15])))();
		}

		void** vtbl;    // 00
		void*  unk04;   // 04
		UInt32 flags;   // 08
		UInt32 formID;  // 0C
		UInt16 unk10;   // 10
		UInt8  formType;  // 12
		UInt8  pad13;   // 13
	};
	static_assert(sizeof(TESForm) == 0x14);
}
