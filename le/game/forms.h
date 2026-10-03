#pragma once
// Skyrim LE のフォーム(武器、防具、魔法など)と所持品(InventoryEntryData、extra data)の配置のうち、Skyshim が使う分。
// 参照元は SKSE 1.7.3 の GameObjects.h / GameForms.h / GameFormComponents.h / GameExtraData.h / GameBSExtraData.h / GameReferences.h。
// RTTI(DYNAMIC_CAST)は使わず、formType と固定のオフセットで読む。
#include "types.h"

namespace skyshim::le::game
{
	// ---- TESForm の仮想関数(番号は SKSE の GameForms.h の宣言順)----
	inline bool        FormHas3D(TESForm* a_form) { return (a_form->*MemberFn<bool (TESForm::*)()>(reinterpret_cast<std::uintptr_t>(a_form->vtbl[0x27])))(); }
	inline const char* FormFullName(TESForm* a_form) { return (a_form->*MemberFn<const char* (TESForm::*)()>(reinterpret_cast<std::uintptr_t>(a_form->vtbl[0x2C])))(); }

	template <class T> T ReadAt(const void* a_base, std::uintptr_t a_offset) { return *reinterpret_cast<const T*>(reinterpret_cast<std::uintptr_t>(a_base) + a_offset); }

	enum : UInt8
	{
		kFormType_Ammo = 0x2A, kFormType_Book = 0x1B, kFormType_SoulGem = 0x34, kFormType_Potion = 0x2E, kFormType_Ingredient = 0x1E,
		kFormType_ScrollItem = 0x17, kFormType_Enchantment = 0x15, kFormType_EffectSetting = 0x12,
	};

	// ---- 共通の部品 ----
	// 装備の種類(BGSEquipType: 仮想関数の 4 番目が GetEquipSlot)。
	inline TESForm* EquipSlotOf(const void* a_equipType)
	{
		if (!a_equipType) return nullptr;
		void** vtbl = *reinterpret_cast<void** const*>(a_equipType);
		return (reinterpret_cast<Dummy*>(const_cast<void*>(a_equipType))->*MemberFn<TESForm* (Dummy::*)()>(reinterpret_cast<std::uintptr_t>(vtbl[4])))();
	}
	// キーワード(BGSKeywordForm: +04 keywords、+08 numKeywords。BGSKeyword の文字列は +14 の BSString)。
	struct KeywordForm
	{
		void**   vtbl;         // 00
		TESForm** keywords;    // 04
		UInt32   numKeywords;  // 08
	};
	inline const char* KeywordText(TESForm* a_keyword) { return a_keyword ? ReadAt<const char*>(a_keyword, 0x14) : nullptr; }

	// フォームの種類ごとの、部品の位置。
	inline const KeywordForm* KeywordFormOf(TESForm* a_form)
	{
		switch (a_form->formType) {
		case kFormType_Weapon: return reinterpret_cast<const KeywordForm*>(reinterpret_cast<std::uintptr_t>(a_form) + 0xA8);
		case kFormType_Armor: return reinterpret_cast<const KeywordForm*>(reinterpret_cast<std::uintptr_t>(a_form) + 0xF8);
		case kFormType_Book: return reinterpret_cast<const KeywordForm*>(reinterpret_cast<std::uintptr_t>(a_form) + 0x88);
		case kFormType_Ammo: return reinterpret_cast<const KeywordForm*>(reinterpret_cast<std::uintptr_t>(a_form) + 0x80);
		case kFormType_Spell: case kFormType_ScrollItem: case kFormType_Ingredient: case kFormType_Potion: case kFormType_Enchantment:
			return reinterpret_cast<const KeywordForm*>(reinterpret_cast<std::uintptr_t>(a_form) + 0x28);  // MagicItem
		case kFormType_EffectSetting: return reinterpret_cast<const KeywordForm*>(reinterpret_cast<std::uintptr_t>(a_form) + 0x24);
		default: return nullptr;
		}
	}
	// 付呪できるもの(TESEnchantableForm: +04 enchantment)。
	inline TESForm* BaseEnchantmentOf(TESForm* a_form)
	{
		switch (a_form->formType) {
		case kFormType_Weapon: return ReadAt<TESForm*>(a_form, 0x4C + 4);
		case kFormType_Armor: return ReadAt<TESForm*>(a_form, 0x30 + 4);
		default: return nullptr;
		}
	}
	inline const void* EquipTypeOf(TESForm* a_form)
	{
		switch (a_form->formType) {
		case kFormType_Weapon: return reinterpret_cast<const void*>(reinterpret_cast<std::uintptr_t>(a_form) + 0x78);
		case kFormType_Armor: return reinterpret_cast<const void*>(reinterpret_cast<std::uintptr_t>(a_form) + 0xD8);
		case kFormType_Spell: case kFormType_ScrollItem: return reinterpret_cast<const void*>(reinterpret_cast<std::uintptr_t>(a_form) + 0x50);
		case kFormType_Shout: return reinterpret_cast<const void*>(reinterpret_cast<std::uintptr_t>(a_form) + 0x24);
		default: return nullptr;
		}
	}

	// ---- 武器(TESObjectWEAP 0x134)----
	struct Weapon
	{
		static float  Speed(TESForm* f) { return ReadAt<float>(f, 0xC0 + 0x04); }
		static float  Reach(TESForm* f) { return ReadAt<float>(f, 0xC0 + 0x08); }
		static float  MinRange(TESForm* f) { return ReadAt<float>(f, 0xC0 + 0x0C); }
		static float  MaxRange(TESForm* f) { return ReadAt<float>(f, 0xC0 + 0x10); }
		static float  Stagger(TESForm* f) { return ReadAt<float>(f, 0xC0 + 0x1C); }
		static UInt8  Type(TESForm* f) { return ReadAt<UInt8>(f, 0xC0 + 0x31); }
		static UInt16 CritDamage(TESForm* f) { return ReadAt<UInt16>(f, 0xF4 + 0x08); }
		static UInt16 AttackDamage(TESForm* f) { return ReadAt<UInt16>(f, 0x68 + 0x04); }
	};
	// ---- 防具(TESObjectARMO 0x124)----
	struct Armor
	{
		static UInt32 Parts(TESForm* f) { return ReadAt<UInt32>(f, 0xE0 + 0x04); }
		static UInt32 WeightClass(TESForm* f) { return ReadAt<UInt32>(f, 0xE0 + 0x08); }
	};
	// ---- 本(TESObjectBOOK 0xAC: data +94 = flags(1) type(1) pad(2) teaches(4))----
	struct Book
	{
		enum : UInt8 { kType_Skill = 1, kType_Spell = 4 };
		static UInt8    Flags(TESForm* f) { return ReadAt<UInt8>(f, 0x94); }
		static UInt8    Type(TESForm* f) { return ReadAt<UInt8>(f, 0x95); }
		static UInt32   TeachesSkill(TESForm* f) { return ReadAt<UInt32>(f, 0x98); }
		static TESForm* TeachesSpell(TESForm* f) { return ReadAt<TESForm*>(f, 0x98); }
	};
	struct SoulGem
	{
		static UInt8 SoulSize(TESForm* f) { return ReadAt<UInt8>(f, 0x8C); }
		static UInt8 GemSize(TESForm* f) { return ReadAt<UInt8>(f, 0x8D); }
	};
	struct Ammo
	{
		static UInt32 Flags(TESForm* f) { return ReadAt<UInt32>(f, 0x8C + 0x04); }
	};
	// ---- 魔法(MagicItem 0x50: fullName +20、effectItemList +34)----
	struct EffectItem
	{
		float    magnitude;  // 00
		UInt32   area;       // 04
		UInt32   duration;   // 08
		TESForm* mgef;       // 0C
		float    cost;       // 10
		UInt32   unk14;      // 14
	};
	struct MagicItem
	{
		static bool Is(TESForm* f)
		{
			switch (f->formType) { case kFormType_Spell: case kFormType_ScrollItem: case kFormType_Ingredient: case kFormType_Potion: case kFormType_Enchantment: return true; default: return false; }
		}
		static const tArray<EffectItem*>& Effects(TESForm* f) { return *reinterpret_cast<const tArray<EffectItem*>*>(reinterpret_cast<std::uintptr_t>(f) + 0x34); }
		static EffectItem* CostliestEffect(TESForm* f)
		{
			return (reinterpret_cast<Dummy*>(f)->*MemberFn<EffectItem* (Dummy::*)(int, bool)>(0x00407860))(5, false);
		}
		static UInt32 Hostile(TESForm* f) { return ReadAt<UInt32>(f, 0x40); }
	};
	struct Spell
	{
		static UInt32 Type(TESForm* f) { return ReadAt<UInt32>(f, 0x6C + 0x08); }
	};
	struct Potion
	{
		static UInt32   Flags(TESForm* f) { return ReadAt<UInt32>(f, 0xA4 + 0x04); }
		static TESForm* UseSound(TESForm* f) { return ReadAt<TESForm*>(f, 0xA4 + 0x10); }
	};
	struct Enchantment
	{
		static TESForm* BaseEnchantment(TESForm* f) { return ReadAt<TESForm*>(f, 0x50 + 0x1C); }
	};
	// ---- 効果(EffectSetting: properties +38)----
	struct Effect
	{
		enum : UInt32 { kFlag_Detrimental = 0x04, kFlag_HideInUI = 0x8000 };
		static UInt32 Flags(TESForm* f) { return ReadAt<UInt32>(f, 0x38 + 0x00); }
		static UInt32 School(TESForm* f) { return ReadAt<UInt32>(f, 0x38 + 0x0C); }
		static UInt32 Resistance(TESForm* f) { return ReadAt<UInt32>(f, 0x38 + 0x10); }
		static UInt32 Level(TESForm* f) { return ReadAt<UInt32>(f, 0x38 + 0x28); }
		static float  CastingTime(TESForm* f) { return ReadAt<float>(f, 0x38 + 0x30); }
		static UInt32 Archetype(TESForm* f) { return ReadAt<UInt32>(f, 0x38 + 0x40); }
		static UInt32 PrimaryValue(TESForm* f) { return ReadAt<UInt32>(f, 0x38 + 0x44); }
		static UInt32 CastType(TESForm* f) { return ReadAt<UInt32>(f, 0x38 + 0x50); }
		static UInt32 DeliveryType(TESForm* f) { return ReadAt<UInt32>(f, 0x38 + 0x54); }
		static float  DelayTime(TESForm* f) { return ReadAt<float>(f, 0x38 + 0x94); }
	};
	// ---- シャウト(TESShout: words +38、3 つ。各 0C: word, spell, recoveryTime。TESWordOfPower: fullName +14、word +1C)----
	struct Shout
	{
		struct Word { TESForm* word; TESForm* spell; float recoveryTime; };
		static const Word* Words(TESForm* f) { return reinterpret_cast<const Word*>(reinterpret_cast<std::uintptr_t>(f) + 0x38); }
		static const char* WordText(TESForm* a_word) { return a_word ? ReadAt<const char*>(a_word, 0x1C) : nullptr; }
	};

	// ---- extra data ----
	enum : UInt32
	{
		kExtraData_ContainerChanges = 0x15, kExtraData_Worn = 0x16, kExtraData_WornLeft = 0x17, kExtraData_Count = 0x24, kExtraData_Health = 0x25,
		kExtraData_Charge = 0x28, kExtraData_Hotkey = 0x49, kExtraData_TextDisplayData = 0x99, kExtraData_Enchantment = 0x9B,
	};
	class BSExtraData
	{
	public:
		virtual ~BSExtraData();
		virtual UInt32 GetType();  // 01
		BSExtraData* next;  // 04
	};
	// 所持品の 1 山(BaseExtraList 0x08: データの鎖と、種類ごとの有無のビット)。
	class BaseExtraList
	{
	public:
		BSExtraData* m_data;      // 00
		UInt8*       m_presence;  // 04(0x18 バイトのビット列)

		bool HasType(UInt32 a_type) const { return m_presence && (m_presence[a_type >> 3] & (1 << (a_type & 7))) != 0; }
		BSExtraData* GetByType(UInt32 a_type) const
		{
			if (!HasType(a_type)) return nullptr;
			for (auto* p = m_data; p; p = p->next)
				if (p->GetType() == a_type) return p;
			return nullptr;
		}
		// 表示名(改名や強化で付いた名前)。無ければ nullptr(基本の名前を使う)。SKSE の GetDisplayName と同じ(ただし名前の生成は行わない)。
		const char* GetDisplayName(TESForm* a_form) const
		{
			float health = 1.0f;
			if (auto* h = GetByType(kExtraData_Health)) health = ReadAt<float>(h, 0x08);
			auto* text = GetByType(kExtraData_TextDisplayData);
			if (!text) return nullptr;
			return (reinterpret_cast<Dummy*>(text)->*MemberFn<const char* (Dummy::*)(TESForm*, float)>(0x00428CA0))(a_form, health);
		}
		SInt32 Count() const { auto* c = GetByType(kExtraData_Count); return c ? ReadAt<UInt16>(c, 0x08) : 1; }
	};

	// ゲームの単方向リスト(先頭のノードが埋め込み)。
	template <class T>
	struct tList
	{
		struct Node { T* item; Node* next; };
		Node head;

		template <class Fn>
		void ForEach(Fn a_fn) const
		{
			for (const Node* n = &head; n; n = n->next) {
				if (!n->item) continue;
				if (!a_fn(n->item)) return;
			}
		}
		UInt32 Count() const { UInt32 c = 0; for (const Node* n = &head; n; n = n->next) if (n->item) ++c; return c; }
		T* Nth(UInt32 a_idx) const { UInt32 i = 0; for (const Node* n = &head; n; n = n->next) { if (!n->item) continue; if (i++ == a_idx) return n->item; } return nullptr; }
	};

	// 所持品のエントリ(フォームと、その山の並び)。
	class InventoryEntryData
	{
	public:
		TESForm*              type;            // 00
		tList<BaseExtraList>* extendDataList;  // 04
		SInt32                countDelta;      // 08

		const char* GenerateName() { return (this->*MemberFn<const char* (InventoryEntryData::*)()>(0x00475AA0))(); }
		SInt32      GetValue() { return (this->*MemberFn<SInt32 (InventoryEntryData::*)()>(0x00475450))(); }
		bool        IsOwnedBy(TESForm* a_actor, bool a_unk) { return (this->*MemberFn<bool (InventoryEntryData::*)(TESForm*, bool)>(0x00477010))(a_actor, a_unk); }
	};
	class ExtraContainerChanges : public BSExtraData
	{
	public:
		struct Data
		{
			tList<InventoryEntryData>* objList;      // 00
			TESForm*                   owner;        // 04
			float                      totalWeight;  // 08
			float                      armorWeight;  // 0C

			InventoryEntryData* FindItemEntry(TESForm* a_item) const
			{
				InventoryEntryData* found = nullptr;
				if (objList) objList->ForEach([&](InventoryEntryData* e) { if (e->type == a_item) { found = e; return false; } return true; });
				return found;
			}
		};
		Data* data;  // 08
	};

	// ---- 参照とアクター ----
	class TESObjectREFR : public TESForm
	{
	public:
		TESForm* BaseForm() { return ReadAt<TESForm*>(this, 0x24); }
		BaseExtraList& ExtraData() { return *reinterpret_cast<BaseExtraList*>(reinterpret_cast<std::uintptr_t>(this) + 0x48); }
		ExtraContainerChanges::Data* ContainerData()
		{
			auto* changes = static_cast<ExtraContainerChanges*>(ExtraData().GetByType(kExtraData_ContainerChanges));
			return changes ? changes->data : nullptr;
		}
	};
	class Actor : public TESObjectREFR
	{
	public:
		enum { kTypeID = kFormType_Character };
		// 手に持っているもの(ActorProcessManager +68 の [0] = 左、[1] = 右)。
		TESForm* GetEquippedObject(bool a_left)
		{
			auto* process = ReadAt<UInt8*>(this, 0x88);
			return process ? reinterpret_cast<TESForm**>(process + 0x68)[a_left ? 0 : 1] : nullptr;
		}
		// 有効な魔法の効果の一覧(MagicTarget +54 の仮想関数 7 番)。
		tList<void>* ActiveEffects()
		{
			auto* target = reinterpret_cast<Dummy*>(reinterpret_cast<std::uintptr_t>(this) + 0x54);
			void** vtbl = *reinterpret_cast<void***>(target);
			return (target->*MemberFn<tList<void>* (Dummy::*)()>(reinterpret_cast<std::uintptr_t>(vtbl[7])))();
		}
	};
	inline Actor* ThePlayer() { return *reinterpret_cast<Actor**>(0x01B2E8E4); }
	// プレイヤーから見た、所持品のエントリの攻撃力と防御力(PlayerCharacter のメンバー関数)。
	inline double PlayerDamageOf(InventoryEntryData* a_entry) { auto* p = ThePlayer(); return p ? (reinterpret_cast<Dummy*>(p)->*MemberFn<double (Dummy::*)(InventoryEntryData*)>(0x00730810))(a_entry) : 0.0; }
	inline double PlayerArmorValueOf(InventoryEntryData* a_entry) { auto* p = ThePlayer(); return p ? (reinterpret_cast<Dummy*>(p)->*MemberFn<double (Dummy::*)(InventoryEntryData*)>(0x007307E0))(a_entry) : 0.0; }
	inline double FormWeight(TESForm* a_form) { return FuncAt<double(__cdecl*)(TESForm*)>(0x00457EC0)(a_form); }

	// 有効な魔法の効果(ActiveEffect)。
	struct ActiveEffect
	{
		enum : UInt32 { kFlag_Inactive = 0x8000 };
		static EffectItem* Effect(void* e) { return ReadAt<EffectItem*>(e, 0x34); }
		static float  Elapsed(void* e) { return ReadAt<float>(e, 0x48); }
		static float  Duration(void* e) { return ReadAt<float>(e, 0x4C); }
		static float  Magnitude(void* e) { return ReadAt<float>(e, 0x50); }
		static UInt32 Flags(void* e) { return ReadAt<UInt32>(e, 0x54); }
	};

	// ---- 装備の処理(EquipManager)----
	class EquipManager
	{
	public:
		static EquipManager* GetSingleton() { return *reinterpret_cast<EquipManager**>(0x012E5FAC); }
		void EquipItem(Actor* a_actor, TESForm* a_item, BaseExtraList* a_extra, SInt32 a_count, TESForm* a_slot, bool a_sound, bool a_preventUnequip, bool a_showMsg, void* a_unk)
		{
			(this->*MemberFn<void (EquipManager::*)(Actor*, TESForm*, BaseExtraList*, SInt32, TESForm*, bool, bool, bool, void*)>(0x006EF3E0))(a_actor, a_item, a_extra, a_count, a_slot, a_sound, a_preventUnequip, a_showMsg, a_unk);
		}
		bool UnequipItem(Actor* a_actor, TESForm* a_item, BaseExtraList* a_extra, SInt32 a_count, TESForm* a_slot, bool a_unk1, bool a_preventEquip, bool a_unk2, bool a_unk3, void* a_unk)
		{
			return (this->*MemberFn<bool (EquipManager::*)(Actor*, TESForm*, BaseExtraList*, SInt32, TESForm*, bool, bool, bool, bool, void*)>(0x006EE560))(a_actor, a_item, a_extra, a_count, a_slot, a_unk1, a_preventEquip, a_unk2, a_unk3, a_unk);
		}
	};
	inline TESForm* RightHandSlot() { return FuncAt<TESForm*(__cdecl*)()>(0x0054C840)(); }
	inline TESForm* LeftHandSlot() { return FuncAt<TESForm*(__cdecl*)()>(0x0054C810)(); }

	// ---- お気に入り(呪文とシャウト)----
	struct MagicFavorites
	{
		void**           vtbl;     // 00
		UInt32           unk04;    // 04
		tArray<TESForm*> spells;   // 08
		tArray<TESForm*> hotkeys;  // 14

		static MagicFavorites* GetSingleton() { return *reinterpret_cast<MagicFavorites**>(0x01B2E39C); }
	};

	// ---- プラグインの一覧(DataHandler +694: tList<ModInfo>、+69C loadedModCount。ModInfo: name +20、author +410、description +418)----
	struct ModInfo
	{
		static const char* Name(const void* m) { return reinterpret_cast<const char*>(reinterpret_cast<std::uintptr_t>(m) + 0x20); }
		static const char* Author(const void* m) { return ReadAt<const char*>(m, 0x410); }
		static const char* Description(const void* m) { return ReadAt<const char*>(m, 0x418); }
	};
	inline const tList<void>* ModList() { auto* dh = *reinterpret_cast<UInt8**>(0x012E2CB8); return dh ? reinterpret_cast<const tList<void>*>(dh + 0x694) : nullptr; }
}
