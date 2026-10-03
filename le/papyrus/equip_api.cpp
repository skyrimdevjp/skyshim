// お気に入りのグループを装備するために SkyUI が使う、SKSE 追加のネイティブ関数(Skyrim LE)。SE 版の src/papyrus/equip_api.cpp と同じ構成。
// (SKI_FavoritesManager が使う: Form.GetName、Weapon.GetWeaponType、Armor.GetSlotMask、Spell.GetEquipType、Actor の装備まわり、Game.IsObjectFavorited)
// アイテム ID(itemId)は SKSE と同じく CRC32(表示名, formID)(item_id.h)。
#include "register.h"
#include "native.h"
#include "../engine.h"
#include "../game/forms.h"
#include "../item_id.h"

#include <string>

namespace skyshim::le::papyrus
{
	namespace
	{
		struct EquipSlotForm : TESForm { enum { kTypeID = kFormType_EquipSlot }; };
		struct WeaponForm : TESForm { enum { kTypeID = kFormType_Weapon }; };
		struct ArmorForm : TESForm { enum { kTypeID = kFormType_Armor }; };
		struct SpellForm : TESForm { enum { kTypeID = kFormType_Spell }; };

		// SKSE の手の番号(装備と解除の関数): 0 = 既定、1 = 右手、2 = 左手
		TESForm* HandSlot(SInt32 a_slot) { return a_slot == 1 ? RightHandSlot() : a_slot == 2 ? LeftHandSlot() : nullptr; }

		std::string FormGetName(TESForm* a_self) { const char* n = a_self ? FormFullName(a_self) : nullptr; return n ? n : ""; }
		SInt32 WeaponGetWeaponType(WeaponForm* a_self) { return a_self ? Weapon::Type(a_self) : 0; }
		SInt32 ArmorGetSlotMask(ArmorForm* a_self) { return a_self ? static_cast<SInt32>(Armor::Parts(a_self)) : 0; }
		EquipSlotForm* SpellGetEquipType(SpellForm* a_self) { return a_self ? static_cast<EquipSlotForm*>(EquipSlotOf(EquipTypeOf(a_self))) : nullptr; }

		// 所持品から、条件に合う装備中の山を探す。
		template <class Match>
		bool FindWorn(Actor* a_actor, Match a_match, bool a_worn, bool a_wornLeft, TESForm*& a_form, BaseExtraList*& a_extra)
		{
			auto* data = a_actor ? a_actor->ContainerData() : nullptr;
			if (!data || !data->objList) return false;
			bool found = false;
			data->objList->ForEach([&](InventoryEntryData* e) {
				if (!e->extendDataList || !e->type || !a_match(e->type)) return true;
				e->extendDataList->ForEach([&](BaseExtraList* x) {
					if ((a_worn && x->HasType(kExtraData_Worn)) || (a_wornLeft && x->HasType(kExtraData_WornLeft))) { a_form = e->type; a_extra = x; found = true; return false; }
					return true;
				});
				return !found;
			});
			return found;
		}

		// 防具の部位マスクに装備している防具。
		TESForm* ActorGetWornForm(Actor* a_self, SInt32 a_mask)
		{
			TESForm* form = nullptr; BaseExtraList* extra = nullptr;
			FindWorn(a_self, [&](TESForm* f) { return f->formType == kFormType_Armor && (Armor::Parts(f) & static_cast<UInt32>(a_mask)) != 0; }, true, true, form, extra);
			return form;
		}
		SInt32 ActorGetWornItemId(Actor* a_self, SInt32 a_mask)
		{
			TESForm* form = nullptr; BaseExtraList* extra = nullptr;
			FindWorn(a_self, [&](TESForm* f) { return f->formType == kFormType_Armor && (Armor::Parts(f) & static_cast<UInt32>(a_mask)) != 0; }, true, true, form, extra);
			return form ? itemid::OfExtra(form, extra) : 0;
		}
		// 0 = 左手、1 = 右手、2 = 声(SKSE と同じ。声は未対応で nullptr)
		TESForm* ActorGetEquippedObject(Actor* a_self, SInt32 a_slot)
		{
			if (!a_self) return nullptr;
			switch (a_slot) { case 0: return a_self->GetEquippedObject(true); case 1: return a_self->GetEquippedObject(false); default: return nullptr; }
		}
		SInt32 ActorGetEquippedItemId(Actor* a_self, SInt32 a_slot)
		{
			if (!a_self) return 0;
			const bool left = a_slot == 0;
			TESForm* equipped = a_self->GetEquippedObject(left);
			if (!equipped) return 0;
			TESForm* form = nullptr; BaseExtraList* extra = nullptr;
			FindWorn(a_self, [&](TESForm* f) { return f == equipped; }, !left, left, form, extra);
			return itemid::OfExtra(equipped, extra);
		}

		void EquipLog(const char* a_what, TESForm* a_item, SInt32 a_slot, SInt32 a_itemId)
		{
			static int s_count = 0;
			if (s_count++ >= 30) return;
			engine::Log("EQUIP %s form=%08X slot=%d itemId=%d", a_what, a_item ? a_item->formID : 0u, a_slot, a_itemId);
		}

		void ActorEquipItemEx(Actor* a_self, TESForm* a_item, SInt32 a_slot, bool a_preventUnequip, bool a_sound)
		{
			auto* mgr = EquipManager::GetSingleton();
			if (!a_self || !a_item || !mgr || !FormHas3D(a_item)) return;
			EquipLog("EquipItemEx", a_item, a_slot, 0);
			mgr->EquipItem(a_self, a_item, nullptr, 1, HandSlot(a_slot), a_sound, a_preventUnequip, false, nullptr);
		}

		// itemId が一致する山を探して、その 1 個を装備する(SKSE の EquipItemById に相当。SE 版と同じ簡略版: 装備していない山を優先する)。
		void ActorEquipItemById(Actor* a_self, TESForm* a_item, SInt32 a_itemId, SInt32 a_slot, bool a_preventUnequip, bool a_sound)
		{
			if (!a_self || !a_item || a_itemId == 0 || !FormHas3D(a_item)) return;
			if (a_item->formType == kFormType_Ammo) { ActorEquipItemEx(a_self, a_item, a_slot, a_preventUnequip, a_sound); return; }
			auto* mgr = EquipManager::GetSingleton();
			auto* data = a_self->ContainerData();
			if (!mgr || !data) return;

			BaseExtraList* match = nullptr;
			if (auto* entry = data->FindItemEntry(a_item); entry && entry->extendDataList) {
				entry->extendDataList->ForEach([&](BaseExtraList* x) {
					if (itemid::OfExtra(a_item, x) != a_itemId) return true;
					const bool worn = x->HasType(kExtraData_Worn) || x->HasType(kExtraData_WornLeft);
					if (!worn) { match = x; return false; }
					if (!match) match = x;
					return true;
				});
			}
			// 一致する山が無くても、基本の名前の ID なら、名前の付いていない山(extra list なし)を装備する。
			if (!match && itemid::OfForm(a_item) != a_itemId) return;
			EquipLog("EquipItemById", a_item, a_slot, a_itemId);
			mgr->EquipItem(a_self, a_item, match, 1, HandSlot(a_slot), a_sound, a_preventUnequip, false, nullptr);
		}

		void ActorUnequipItemEx(Actor* a_self, TESForm* a_item, SInt32 a_slot, bool a_preventEquip)
		{
			auto* mgr = EquipManager::GetSingleton();
			if (!a_self || !a_item || !mgr || !FormHas3D(a_item)) return;
			EquipLog("UnequipItemEx", a_item, a_slot, 0);
			mgr->UnequipItem(a_self, a_item, nullptr, 1, HandSlot(a_slot), true, a_preventEquip, true, false, nullptr);
		}

		// お気に入りに入っているか。呪文とシャウトは、お気に入りの一覧にあるか。それ以外は、所持品のどれかに「お気に入り」(ExtraHotkey)の印があるか。
		bool GameIsObjectFavorited(StaticFunctionTag*, TESForm* a_form)
		{
			if (!a_form) return false;
			if (a_form->formType == kFormType_Spell || a_form->formType == kFormType_Shout) {
				auto* fav = MagicFavorites::GetSingleton();
				if (!fav) return false;
				for (UInt32 i = 0; i < fav->spells.count; ++i)
					if (fav->spells.entries[i] == a_form) return true;
				return false;
			}
			auto* data = ThePlayer() ? ThePlayer()->ContainerData() : nullptr;
			auto* entry = data ? data->FindItemEntry(a_form) : nullptr;
			if (!entry || !entry->extendDataList) return false;
			bool found = false;
			entry->extendDataList->ForEach([&](BaseExtraList* x) { if (x->HasType(kExtraData_Hotkey)) { found = true; return false; } return true; });
			return found;
		}
	}

	void RegisterEquip(VMClassRegistry* a_registry)
	{
		// Spell.GetEquipType は EquipSlot 型を返す。ゲームは「EquipSlot」という型を知らないため、先にフォームの種類に名前を結び付ける(SKSE と同じ)。
		a_registry->RegisterForm(kFormType_EquipSlot, "EquipSlot");
		VMClassInfo* info = nullptr;
		const bool resolved = a_registry->GetFormTypeClass(kFormType_EquipSlot, &info) && info;
		if (info) info->Release();
		engine::Log("EQUIPSLOT_TYPE register=1 typeID=%u resolved=%d", static_cast<unsigned>(kFormType_EquipSlot), resolved ? 1 : 0);

		Register(a_registry, "Form", "GetName", FormGetName);
		Register(a_registry, "Weapon", "GetWeaponType", WeaponGetWeaponType);
		Register(a_registry, "Armor", "GetSlotMask", ArmorGetSlotMask);
		Register(a_registry, "Spell", "GetEquipType", SpellGetEquipType);
		Register(a_registry, "Actor", "GetWornForm", ActorGetWornForm);
		Register(a_registry, "Actor", "GetEquippedObject", ActorGetEquippedObject);
		Register(a_registry, "Actor", "GetEquippedItemId", ActorGetEquippedItemId);
		Register(a_registry, "Actor", "GetWornItemId", ActorGetWornItemId);
		Register(a_registry, "Actor", "EquipItemEx", ActorEquipItemEx);
		Register(a_registry, "Actor", "EquipItemById", ActorEquipItemById);
		Register(a_registry, "Actor", "UnequipItemEx", ActorUnequipItemEx);
		Register(a_registry, "Game", "IsObjectFavorited", GameIsObjectFavorited);
	}
}
