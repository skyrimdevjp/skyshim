// お気に入りのグループを装備するために SkyUI が使う、SKSE 追加のネイティブ関数。
// (SKI_FavoritesManager が使う: Form.GetName、Weapon.GetWeaponType、Armor.GetSlotMask、Spell.GetEquipType、
//  Actor の装備まわり、Game.IsObjectFavorited、Input.GetMappedControl)
//
// 入力: Input.GetMappedControl は、キー番号から操作名を求める(変換表は events.cpp)。
//
// アイテム ID(itemId)について: SKSE と同じく、CRC32(表示名, formID) で求める(item_id.h)。保存される番号ではない。
// GetEquippedItemId / GetWornItemId は、装備している山(extra list)の表示名から求め、EquipItemById は、同じ値になる山を探して装備する。
#include "../engine.h"
#include "../events/events.h"
#include "../item_id.h"

#include "RE/Skyrim.h"

#include <cstdio>
#include <string>

namespace skyshim::papyrus
{
	namespace
	{
		// SKSE の手の番号(装備と解除の関数): 0 = 既定、1 = 右手、2 = 左手
		const RE::BGSEquipSlot* HandSlot(std::int32_t a_slot)
		{
			auto* mgr = RE::BGSDefaultObjectManager::GetSingleton();
			if (!mgr) return nullptr;
			switch (a_slot) {
			case 1: return static_cast<const RE::BGSEquipSlot*>(mgr->GetObject(RE::DEFAULT_OBJECT::kRightHandEquip));
			case 2: return static_cast<const RE::BGSEquipSlot*>(mgr->GetObject(RE::DEFAULT_OBJECT::kLeftHandEquip));
			default: return nullptr;
			}
		}

		// ---- Form / Weapon / Armor / Spell ----

		std::string FormGetName(RE::TESForm* a_self)
		{
			const char* name = a_self ? a_self->GetName() : nullptr;
			return name ? std::string(name) : std::string();
		}

		std::int32_t WeaponGetWeaponType(RE::TESObjectWEAP* a_self) { return a_self ? static_cast<std::int32_t>(a_self->GetWeaponType()) : 0; }

		std::int32_t ArmorGetSlotMask(RE::TESObjectARMO* a_self) { return a_self ? static_cast<std::int32_t>(a_self->GetSlotMask()) : 0; }

		// 呪文の装備スロット(右手、左手、どちらでも、両手、声)を表すフォームを返す。
		RE::BGSEquipSlot* SpellGetEquipType(RE::SpellItem* a_self) { return a_self ? a_self->GetEquipSlot() : nullptr; }

		// ---- Actor ----

		// 防具の部位マスクに装備している防具を返す。
		RE::TESForm* ActorGetWornForm(RE::Actor* a_self, std::int32_t a_mask)
		{
			return a_self ? a_self->GetWornArmor(static_cast<RE::BGSBipedObjectForm::BipedObjectSlot>(a_mask)) : nullptr;
		}

		// 0 = 左手、1 = 右手、2 = 声(シャウトまたはパワー)
		RE::TESForm* ActorGetEquippedObject(RE::Actor* a_self, std::int32_t a_slot)
		{
			if (!a_self) return nullptr;
			switch (a_slot) {
			case 0: return a_self->GetEquippedObject(true);
			case 1: return a_self->GetEquippedObject(false);
			case 2: return a_self->selectedPower;
			default: return nullptr;
			}
		}

		// 装備している山(extra list)を、所持品のエントリから探す。右手は kWorn、左手は kWornLeft の印が付いている。
		RE::ExtraDataList* FindWornList(RE::Actor* a_actor, RE::TESForm* a_form, bool a_left)
		{
			auto* changes = a_actor ? a_actor->GetInventoryChanges() : nullptr;
			if (!changes || !changes->entryList || !a_form) return nullptr;
			for (auto* entry : *changes->entryList) {
				if (!entry || entry->object != a_form || !entry->extraLists) continue;
				for (auto* x : *entry->extraLists)
					if (x && x->HasType(a_left ? RE::ExtraDataType::kWornLeft : RE::ExtraDataType::kWorn)) return x;
			}
			return nullptr;
		}

		// 0 = 左手、1 = 右手。装備していなければ 0。
		std::int32_t ActorGetEquippedItemId(RE::Actor* a_self, std::int32_t a_slot)
		{
			if (!a_self) return 0;
			const bool left = a_slot == 0;
			auto*      form = a_self->GetEquippedObject(left);
			return form ? itemid::OfExtra(form, FindWornList(a_self, form, left)) : 0;
		}

		std::int32_t ActorGetWornItemId(RE::Actor* a_self, std::int32_t a_mask)
		{
			auto* form = a_self ? a_self->GetWornArmor(static_cast<RE::BGSBipedObjectForm::BipedObjectSlot>(a_mask)) : nullptr;
			return form ? itemid::OfExtra(form, FindWornList(a_self, form, false)) : 0;
		}

		// 装備と解除の記録(常に出す。最初の 30 件まで)。クラッシュの直前に装備の処理があったかを、ログで確かめるため。
		void EquipLog(const char* a_what, RE::TESForm* a_item, std::int32_t a_slot, std::int32_t a_itemId)
		{
			static int s_count = 0;
			if (s_count++ >= 30) return;
			char line[160];
			std::snprintf(line, sizeof(line), "EQUIP %s form=%08X slot=%d itemId=%d", a_what, a_item ? a_item->GetFormID() : 0u, a_slot, a_itemId);
			engine::LogCall(line);
		}

		// ActorEquipManager::EquipObject / UnequipObject の後ろ 4 つの引数は、SKSE の EquipItemEx / UnequipItemEx が渡す値と同じにする
		// (装備: 音, 外さない, false, false。解除: true, 着けない, true, false)。
		// 以前は「キューに入れず、その場で適用(applyNow = true)」で呼んでいた。Papyrus のスレッドから 3D の更新をその場で行うことになり、
		// SKSE はこれをしない。ロード後に古い参照へアクセスして落ちる問題(問題 21)の疑いの 1 つとして、SKSE と同じ値に戻した。
		void Equip(RE::Actor* a_actor, RE::TESForm* a_item, std::int32_t a_slot, bool a_preventUnequip, bool a_sound)
		{
			auto* mgr = RE::ActorEquipManager::GetSingleton();
			if (!a_actor || !a_item || !mgr) return;
			EquipLog("EquipItemEx", a_item, a_slot, 0);
			if (auto* spell = a_item->As<RE::SpellItem>()) {
				mgr->EquipSpell(a_actor, spell, HandSlot(a_slot));
			} else if (auto* shout = a_item->As<RE::TESShout>()) {
				mgr->EquipShout(a_actor, shout);
			} else if (auto* object = a_item->As<RE::TESBoundObject>()) {
				mgr->EquipObject(a_actor, object, nullptr, 1, HandSlot(a_slot), a_sound, a_preventUnequip, false, false);
			}
		}

		void ActorEquipItemEx(RE::Actor* a_self, RE::TESForm* a_item, std::int32_t a_slot, bool a_preventUnequip, bool a_sound)
		{
			Equip(a_self, a_item, a_slot, a_preventUnequip, a_sound);
		}

		// itemId が一致する山(extra list)を探して、その 1 個を装備する(SKSE の EquipItemById に相当)。
		// SKSE との違い: SKSE は「同じ種類をすでに両手に持っている」「二刀流で 2 本目が無い」などの場合分けを細かく行うが、
		// ここでは、装備していない山を優先して選び、あとはゲームの装備処理に任せる。
		void ActorEquipItemById(RE::Actor* a_self, RE::TESForm* a_item, std::int32_t a_itemId, std::int32_t a_slot, bool a_preventUnequip, bool a_sound)
		{
			if (!a_self || !a_item) return;
			if (a_itemId == 0) return;  // SKSE と同じ: ID が無ければ何もしない
			if (a_item->IsAmmo()) {     // 矢弾は、強化も付呪もできないので、区別せずに装備する
				Equip(a_self, a_item, a_slot, a_preventUnequip, a_sound);
				return;
			}
			auto* mgr = RE::ActorEquipManager::GetSingleton();
			auto* object = a_item->As<RE::TESBoundObject>();
			auto* changes = a_self->GetInventoryChanges();
			if (!mgr || !object || !changes || !changes->entryList) return;

			RE::ExtraDataList* match = nullptr;
			for (auto* entry : *changes->entryList) {
				if (!entry || entry->object != object || !entry->extraLists) continue;
				for (auto* x : *entry->extraLists) {
					if (!x || itemid::OfExtra(a_item, x) != a_itemId) continue;
					const bool worn = x->HasType(RE::ExtraDataType::kWorn) || x->HasType(RE::ExtraDataType::kWornLeft);
					if (!worn) { match = x; break; }
					if (!match) match = x;
				}
				break;
			}
			// 一致する山が無くても、基本の名前の ID なら、名前の付いていない山(extra list なし)を装備する。
			if (!match && itemid::OfForm(a_item) != a_itemId) return;
			EquipLog("EquipItemById", a_item, a_slot, a_itemId);
			mgr->EquipObject(a_self, object, match, 1, HandSlot(a_slot), a_sound, a_preventUnequip, false, false);
		}

		void ActorUnequipItemEx(RE::Actor* a_self, RE::TESForm* a_item, std::int32_t a_slot, bool a_preventEquip)
		{
			auto* mgr = RE::ActorEquipManager::GetSingleton();
			auto* object = a_item ? a_item->As<RE::TESBoundObject>() : nullptr;
			if (!a_self || !object || !mgr) return;
			EquipLog("UnequipItemEx", a_item, a_slot, 0);
			mgr->UnequipObject(a_self, object, nullptr, 1, HandSlot(a_slot), true, a_preventEquip, true, false, nullptr);
		}

		// ---- Game / Input ----

		// お気に入りに入っているか。呪文とシャウトは、お気に入りの一覧にあるか。それ以外は、所持品のどれかに「お気に入り」の印があるか。
		bool GameIsObjectFavorited(RE::StaticFunctionTag*, RE::TESForm* a_form)
		{
			if (!a_form) return false;
			if (a_form->Is(RE::FormType::Spell, RE::FormType::Shout)) {
				auto* favorites = RE::MagicFavorites::GetSingleton();
				if (!favorites) return false;
				for (auto* f : favorites->spells)
					if (f == a_form) return true;
				return false;
			}
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* changes = player ? player->GetInventoryChanges() : nullptr;
			if (!changes || !changes->entryList) return false;
			for (auto* entry : *changes->entryList) {
				if (!entry || entry->object != a_form || !entry->extraLists) continue;
				for (auto* extra : *entry->extraLists)
					if (extra && extra->HasType(RE::ExtraDataType::kHotkey)) return true;
			}
			return false;
		}

		// キー番号に割り当てられている操作(ゲームプレイ時)の名前を返す。割り当てが無ければ空(変換は events.cpp)。
		// キー番号: キーボード 0〜255、マウス 256〜265、ゲームパッド 266〜
		std::string InputGetMappedControl(RE::StaticFunctionTag*, std::int32_t a_key)
		{
			return events::MappedControl(a_key);
		}
	}

	bool RegisterEquip(RE::BSScript::IVirtualMachine* a_vm)
	{
		if (!a_vm) return false;
		// Spell.GetEquipType() は EquipSlot 型のオブジェクトを返す。ゲーム本体は「EquipSlot」という型を知らないため、
		// 関数を登録する前に、フォームの種類(EquipSlot)に、型の名前を結び付ける(SKSE も、起動時に同じことをしている)。
		// 登録しないと、「Native function GetEquipType ... does not match existing signature」で、関数が結び付かない。
		const auto equipSlotTypeID = static_cast<RE::VMTypeID>(RE::FormType::EquipSlot);
		const bool registered = a_vm->RegisterObjectType(equipSlotTypeID, "EquipSlot");

		// 型の登録のあと、その型を、ID と名前で、実際に解決しておく(必要な手順)。関数を作るとき、戻り値の型を ID から引くため、
		// ここで解決しておかないと、戻り値の型が「なし」になり、宣言と一致しない(1.7.104 の実機で、解決を入れたところ、エラーが消えた)。
		// 結果は、確認用に skyshim.log へも出す(EQUIPSLOT_TYPE の行)。
		{
			RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> byID;
			RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> byName;
			RE::VMTypeID                                      idOfName = static_cast<RE::VMTypeID>(0);
			const bool gotByID = a_vm->GetScriptObjectType(equipSlotTypeID, byID) && byID;
			const bool gotByName = a_vm->GetScriptObjectType("EquipSlot", byName) && byName;
			const bool gotID = a_vm->GetTypeIDForScriptObject("EquipSlot", idOfName);
			char       buf[200];
			std::snprintf(buf, sizeof(buf), "EQUIPSLOT_TYPE register=%d typeID=%u byID=%d byName=%d nameToID=%d(%u)", registered ? 1 : 0,
				static_cast<unsigned>(equipSlotTypeID), gotByID ? 1 : 0, gotByName ? 1 : 0, gotID ? 1 : 0, static_cast<unsigned>(idOfName));
			engine::LogCall(buf);
		}

		a_vm->RegisterFunction("GetName", "Form", FormGetName);
		a_vm->RegisterFunction("GetWeaponType", "Weapon", WeaponGetWeaponType);
		a_vm->RegisterFunction("GetSlotMask", "Armor", ArmorGetSlotMask);
		a_vm->RegisterFunction("GetEquipType", "Spell", SpellGetEquipType);
		a_vm->RegisterFunction("GetWornForm", "Actor", ActorGetWornForm);
		a_vm->RegisterFunction("GetEquippedObject", "Actor", ActorGetEquippedObject);
		a_vm->RegisterFunction("GetEquippedItemId", "Actor", ActorGetEquippedItemId);
		a_vm->RegisterFunction("GetWornItemId", "Actor", ActorGetWornItemId);
		a_vm->RegisterFunction("EquipItemEx", "Actor", ActorEquipItemEx);
		a_vm->RegisterFunction("EquipItemById", "Actor", ActorEquipItemById);
		a_vm->RegisterFunction("UnequipItemEx", "Actor", ActorUnequipItemEx);
		a_vm->RegisterFunction("IsObjectFavorited", "Game", GameIsObjectFavorited);
		a_vm->RegisterFunction("GetMappedControl", "Input", InputGetMappedControl);
		return true;
	}
}
