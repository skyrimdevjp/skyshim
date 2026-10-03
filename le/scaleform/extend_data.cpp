// 拡張データ(skse.ExtendData)の付与(Skyrim LE)。
// ゲームは、一覧の項目(ActionScript のオブジェクト)を作るとき、名前や数などの標準の値を入れる。SKSE 1.7.3 はその直後に割り込み、
// formType、formId、itemId、武器の種類、効果などを足す(ScaleformExtendedData.cpp、Hooks_Scaleform.cpp)。ここも同じ場所・同じ項目名にする。
//   所持品・取引・コンテナ: StandardItemData の構築(0x008433B0+0x49 の call)      魔法: MagicItemData の構築(0x008742E0+0x49 の call)
//   お気に入り: 0x0085C580+0x96(アイテム)、0x0085C030+0x41(魔法)、0x0085C2E0+0x64(吸血鬼の王)への飛び込み
//   付呪: 0x0084E450+0x9D   鍛冶: 0x00856C40+0x9D   作成: 0x0084E130+0x9D   錬金: 0x0084E540+0xA0、分類の引数 0x0084F7A0+0x4F3
//   コンテナの分類(ForceContainerCategorization): 0x0084B4C0+0x45   マップのホイール(EnableMapMenuMouseWheel): 0x00899FD0+0x169
#include "extend_data.h"
#include "inject.h"
#include "../game/forms.h"
#include "../game/scaleform.h"
#include "../game/ui.h"
#include "../hook.h"
#include "../item_id.h"

#include <windows.h>
#include <cmath>
#include <cstring>

namespace skyshim::le::scaleform
{
	using namespace skyshim::le::game;

	namespace
	{
		void (*g_log)(const char*, ...) = nullptr;
		UInt8 g_forceContainerCategorization = 0;  // 0 以外なら、コンテナを常に分類する
		UInt8 g_disableMapMenuMouseWheel = 1;      // 1 ならゲームが無効にする(既定)

		void SetNumber(GFxValue& o, const char* a_name, double a_value) { GFxValue v(a_value); o.SetMember(a_name, &v); }
		void SetBool(GFxValue& o, const char* a_name, bool a_value) { GFxValue v(a_value); o.SetMember(a_name, &v); }
		void SetText(GFxValue& o, const char* a_name, const char* a_text) { if (a_text) { GFxValue v(a_text); o.SetMember(a_name, &v); } }  // フォームの名前は共有文字列なので、そのまま指してよい

		// キーワードを、「編集用の名前 = 真」の形のオブジェクトにして渡す(SKSE の RegisterKeywords と同じ)。
		void AddKeywords(GFxValue& o, GFxMovieView* a_view, TESForm* a_form)
		{
			const KeywordForm* kf = KeywordFormOf(a_form);
			if (!kf) return;
			GFxValue root;
			a_view->CreateObject(&root);
			if (kf->keywords)
				for (UInt32 i = 0; i < kf->numKeywords; ++i)
					if (const char* text = KeywordText(kf->keywords[i]); text && *text) SetBool(root, text, true);
			o.SetMember("keywords", &root);
		}

		void CommonItemData(GFxValue& o, TESForm* a_form)
		{
			if (!a_form || !o.IsObject()) return;
			SetNumber(o, "formType", a_form->GetFormType());
			SetNumber(o, "formId", a_form->formID);
		}

		void StandardItemData(GFxValue& o, TESForm* a_form)
		{
			if (!a_form || !o.IsObject()) return;
			switch (a_form->formType) {
			case kFormType_Armor:
				SetNumber(o, "partMask", Armor::Parts(a_form));
				SetNumber(o, "weightClass", Armor::WeightClass(a_form));
				break;
			case kFormType_Ammo:
				SetNumber(o, "flags", Ammo::Flags(a_form));
				break;
			case kFormType_Weapon:
				SetNumber(o, "subType", Weapon::Type(a_form));  // 旧名
				SetNumber(o, "weaponType", Weapon::Type(a_form));
				SetNumber(o, "speed", Weapon::Speed(a_form));
				SetNumber(o, "reach", Weapon::Reach(a_form));
				SetNumber(o, "stagger", Weapon::Stagger(a_form));
				SetNumber(o, "critDamage", Weapon::CritDamage(a_form));
				SetNumber(o, "minRange", Weapon::MinRange(a_form));
				SetNumber(o, "maxRange", Weapon::MaxRange(a_form));
				SetNumber(o, "baseDamage", Weapon::AttackDamage(a_form));
				if (auto* slot = EquipSlotOf(EquipTypeOf(a_form))) SetNumber(o, "equipSlot", slot->formID);
				break;
			case kFormType_SoulGem:
				SetNumber(o, "soulSize", SoulGem::SoulSize(a_form));
				SetNumber(o, "gemSize", SoulGem::GemSize(a_form));
				break;
			case kFormType_Potion:
				SetNumber(o, "flags", Potion::Flags(a_form));
				break;
			case kFormType_Book:
				SetNumber(o, "flags", Book::Flags(a_form));
				SetNumber(o, "bookType", Book::Type(a_form));
				if (Book::Flags(a_form) & Book::kType_Spell) SetNumber(o, "teachesSpell", Book::TeachesSpell(a_form) ? static_cast<double>(Book::TeachesSpell(a_form)->formID) : -1.0);
				else if (Book::Flags(a_form) & Book::kType_Skill) SetNumber(o, "teachesSkill", Book::TeachesSkill(a_form));
				break;
			default: break;
			}
		}

		void EffectSettingData(GFxValue& o, TESForm* a_mgef)
		{
			SetText(o, "effectName", FormFullName(a_mgef));
			SetNumber(o, "subType", Effect::School(a_mgef));  // 旧名
			SetNumber(o, "effectFlags", Effect::Flags(a_mgef));
			SetNumber(o, "school", Effect::School(a_mgef));
			SetNumber(o, "skillLevel", Effect::Level(a_mgef));
			SetNumber(o, "archetype", Effect::Archetype(a_mgef));
			SetNumber(o, "deliveryType", Effect::DeliveryType(a_mgef));
			SetNumber(o, "castTime", Effect::CastingTime(a_mgef));
			SetNumber(o, "delayTime", Effect::DelayTime(a_mgef));
			SetNumber(o, "actorValue", Effect::PrimaryValue(a_mgef));
			SetNumber(o, "castType", Effect::CastType(a_mgef));
			SetNumber(o, "magicType", Effect::Resistance(a_mgef));
		}

		// 魔法に関するフォーム(呪文、巻物、ポーション、材料、付呪、効果、シャウト)の項目(SKSE の MagicItemData)。
		void MagicItemData(GFxValue& o, GFxMovieView* a_view, TESForm* a_form)
		{
			if (!a_form || !o.IsObject()) return;
			if (MagicItem::Is(a_form)) {
				SetText(o, "spellName", FormFullName(a_form));
				if (auto* effect = MagicItem::CostliestEffect(a_form); effect && effect->mgef) {
					SetNumber(o, "magnitude", effect->magnitude);
					SetNumber(o, "duration", effect->duration);
					SetNumber(o, "area", effect->area);
					EffectSettingData(o, effect->mgef);  // SkyUI は、効果の値を同じオブジェクトから読む
				}
				if (a_form->formType == kFormType_Spell || a_form->formType == kFormType_ScrollItem) {
					SetNumber(o, "spellType", Spell::Type(a_form));
					if (auto* slot = EquipSlotOf(EquipTypeOf(a_form))) SetNumber(o, "equipSlot", slot->formID);
				}
				if (a_form->formType == kFormType_Potion) {
					if (auto* sound = Potion::UseSound(a_form)) {
						GFxValue useSound;
						a_view->CreateObject(&useSound);
						CommonItemData(useSound, sound);
						o.SetMember("useSound", &useSound);
					}
				}
				if (a_form->formType == kFormType_Enchantment) {
					SetNumber(o, "flags", MagicItem::Hostile(a_form));
					GFxValue base;
					a_view->CreateObject(&base);
					CommonItemData(base, Enchantment::BaseEnchantment(a_form));
					o.SetMember("baseEnchant", &base);
				}
			} else if (a_form->formType == kFormType_EffectSetting) {
				EffectSettingData(o, a_form);
			} else if (a_form->formType == kFormType_Shout) {
				SetText(o, "fullName", FormFullName(a_form));
				GFxValue words;
				a_view->CreateArray(&words);
				const Shout::Word* w = Shout::Words(a_form);
				for (int i = 0; i < 3; ++i) {
					GFxValue word;
					a_view->CreateObject(&word);
					if (w[i].word) {
						SetText(word, "word", FormFullName(w[i].word));
						SetText(word, "fullName", Shout::WordText(w[i].word));
					}
					SetNumber(word, "recoveryTime", w[i].recoveryTime);
					CommonItemData(word, w[i].spell);
					words.PushBack(&word);
				}
				o.SetMember("words", &words);
			}
		}

		// 所持品のエントリに依る値(キーワード、攻撃力、防御力)。
		void InventoryData(GFxValue& o, GFxMovieView* a_view, InventoryEntryData* a_entry)
		{
			TESForm* form = a_entry ? a_entry->type : nullptr;
			if (!form || !o.IsObject()) return;
			AddKeywords(o, a_view, form);
			switch (form->formType) {
			case kFormType_Armor: SetNumber(o, "armor", std::round(PlayerArmorValueOf(a_entry))); break;
			case kFormType_Weapon: case kFormType_Ammo: SetNumber(o, "damage", std::round(PlayerDamageOf(a_entry))); break;
			default: break;
			}
		}

		void ItemInfoData(GFxValue& o, InventoryEntryData* a_entry)
		{
			if (!a_entry || !a_entry->type || !o.IsObject()) return;
			SetNumber(o, "value", a_entry->GetValue());
			SetNumber(o, "weight", FormWeight(a_entry->type));
			SetBool(o, "isStolen", !a_entry->IsOwnedBy(ThePlayer(), true));
		}

		void CraftDisenchantData(GFxValue& o, InventoryEntryData* a_entry)
		{
			if (!a_entry || !a_entry->type || !o.IsObject()) return;
			TESForm* enchantment = BaseEnchantmentOf(a_entry->type);
			if (!enchantment && a_entry->extendDataList) {
				a_entry->extendDataList->ForEach([&](BaseExtraList* x) {
					if (auto* e = x->GetByType(kExtraData_Enchantment)) { enchantment = ReadAt<TESForm*>(e, 0x08); return false; }
					return true;
				});
			}
			if (enchantment) SetText(o, "effectName", FormFullName(enchantment));
		}

		// アイテムの一覧の 1 項目(所持品、取引、コンテナ、お気に入り、鍛冶、作成)。
		void ExtendEntry(GFxValue& o, GFxMovieView* a_view, InventoryEntryData* a_entry, bool a_itemInfo)
		{
			if (!a_entry || !a_entry->type) return;
			CommonItemData(o, a_entry->type);
			if (a_itemInfo) ItemInfoData(o, a_entry);
			StandardItemData(o, a_entry->type);
			InventoryData(o, a_view, a_entry);
			MagicItemData(o, a_view, a_entry->type);
		}

		// ---- 所持品・取引・コンテナ(StandardItemData の構築)----
		struct StandardItemDataObj { void** vtbl; InventoryEntryData* objDesc; void* unk08; UInt32 unk0C; GFxValue fxValue; };
		static_assert(sizeof(StandardItemDataObj) == 0x20);
		constexpr std::uintptr_t kStandardItemDataCtor = 0x00842140;
		void* __fastcall StandardItemDataCtorHook(StandardItemDataObj* a_self, void*, GFxMovieView** a_view, InventoryEntryData* a_objDesc, int a_unk)
		{
			auto* result = (reinterpret_cast<Dummy*>(a_self)->*MemberFn<void* (Dummy::*)(GFxMovieView**, InventoryEntryData*, int)>(kStandardItemDataCtor))(a_view, a_objDesc, a_unk);
			if (ExtendDataRequested() && a_view && *a_view && a_objDesc) ExtendEntry(a_self->fxValue, *a_view, a_objDesc, false);
			return result;
		}

		// ---- 魔法(MagicItemData の構築)----
		struct MagicItemDataObj { void** vtbl; UInt32 unk04; UInt16 unk08; UInt16 unk0A; TESForm* form; GFxValue fxValue; };
		static_assert(sizeof(MagicItemDataObj) == 0x20);
		constexpr std::uintptr_t kMagicItemDataCtor = 0x00873D70;
		void* __fastcall MagicItemDataCtorHook(MagicItemDataObj* a_self, void*, GFxMovieView** a_view, TESForm* a_form, int a_unk)
		{
			auto* result = (reinterpret_cast<Dummy*>(a_self)->*MemberFn<void* (Dummy::*)(GFxMovieView**, TESForm*, int)>(kMagicItemDataCtor))(a_view, a_form, a_unk);
			if (ExtendDataRequested() && a_view && *a_view && a_form) {
				CommonItemData(a_self->fxValue, a_form);
				MagicItemData(a_self->fxValue, *a_view, a_form);
			}
			return result;
		}

		// ---- お気に入り(SKSE の favMenuDataHook)----
		void __stdcall FavSetItemData(IMenu* a_menu, GFxValue* a_obj, InventoryEntryData* a_entry)
		{
			if (!ExtendDataRequested() || !a_menu || !a_menu->view || !a_obj || !a_entry || !a_entry->type) return;
			ExtendEntry(*a_obj, a_menu->view, a_entry, false);
			SetNumber(*a_obj, "itemId", itemid::OfEntry(a_entry->type, a_entry));
		}
		void __stdcall FavSetMagicData(GFxMovieView* a_view, GFxValue* a_obj, TESForm* a_form)
		{
			if (!ExtendDataRequested() || !a_view || !a_obj || !a_form) return;
			CommonItemData(*a_obj, a_form);
			MagicItemData(*a_obj, a_view, a_form);
			SetNumber(*a_obj, "itemId", itemid::OfForm(a_form));
		}

		constexpr std::uintptr_t kFavItemBase = 0x0085C580, kFavItemReturn = kFavItemBase + 0x9F;
		constexpr std::uintptr_t kFavMagicBase = 0x0085C030, kFavMagicReturn = kFavMagicBase + 0x49;
		constexpr std::uintptr_t kFavVampireBase = 0x0085C2E0, kFavVampireReturn = kFavVampireBase + 0x6C;
		std::uintptr_t g_favItemReturn = kFavItemReturn, g_favMagicReturn = kFavMagicReturn, g_favVampireReturn = kFavVampireReturn;
		constexpr std::uintptr_t kGetName = 0x00452300;
		std::uintptr_t g_getName = kGetName;

		// 置き換えた命令: call eax(CreateObject)/ mov ecx,esi / call 005E8920(数を返す。[esi+8] と同じ)。containerObj は戻った時点の [esp+20h]。
		__declspec(naked) void FavSetItemData_Entry()
		{
			__asm {
				call eax
				lea eax, [esp + 0x20]
				pushad
				push esi
				push eax
				push ebp
				call FavSetItemData
				popad
				mov eax, [esi + 8]
				jmp dword ptr [g_favItemReturn]
			}
		}
		// 置き換えた命令: call edx(CreateObject)/ push ebp / call GetName。containerObj は [esp+28h]、edi は FavData*(先頭が GFxMovieView**)。
		__declspec(naked) void FavSetMagicData_Entry()
		{
			__asm {
				call edx
				lea eax, [esp + 0x28]
				pushad
				push ebp
				push eax
				mov eax, [edi]
				mov eax, [eax]
				push eax
				call FavSetMagicData
				popad
				push ebp
				call dword ptr [g_getName]
				jmp dword ptr [g_favMagicReturn]
			}
		}
		__declspec(naked) void FavSetVampireData_Entry()
		{
			__asm {
				call edx
				lea eax, [esp + 0x28]
				pushad
				push esi
				push eax
				mov eax, [edi]
				mov eax, [eax]
				push eax
				call FavSetMagicData
				popad
				push esi
				call dword ptr [g_getName]
				jmp dword ptr [g_favVampireReturn]
			}
		}

		// ---- 付呪(EnchantConstructMenu::CategoryListEntry::SetData に、メニューを 1 つ足して呼ぶ)----
		struct CategoryListEntry { void** vtbl; UInt32 unk04; UInt32 filterFlag; UInt8 bEquipped; UInt8 bEnabled; UInt16 pad0E; void* data; };
		enum : UInt32 { kFilter_EnchantWeapon = 0x1, kFilter_DisenchantWeapon = 0x2, kFilter_EnchantArmor = 0x4, kFilter_DisenchantArmor = 0x8, kFilter_EffectWeapon = 0x10, kFilter_EffectArmor = 0x20, kFilter_SoulGem = 0x40 };
		constexpr std::uintptr_t kEnchantSetData = 0x0084CF60;
		constexpr std::uintptr_t kEnchantBase = 0x0084E450, kEnchantReturn = kEnchantBase + 0xA2;
		std::uintptr_t g_enchantReturn = kEnchantReturn;

		void __fastcall EnchantSetDataHook(CategoryListEntry* a_self, void*, UInt8* a_subMenu, GFxValue* a_obj)
		{
			(reinterpret_cast<Dummy*>(a_self)->*MemberFn<void (Dummy::*)(GFxValue*)>(kEnchantSetData))(a_obj);
			if (!ExtendDataRequested() || !a_subMenu || !a_obj) return;
			auto* view = ReadAt<GFxMovieView*>(a_subMenu, 0x0C);  // CraftingSubMenu::view
			if (!view) return;
			switch (a_self->filterFlag) {
			case kFilter_EnchantWeapon: case kFilter_DisenchantWeapon: case kFilter_EnchantArmor: case kFilter_DisenchantArmor: case kFilter_SoulGem: {
				auto* entry = static_cast<InventoryEntryData*>(a_self->data);
				if (entry && entry->type) {
					ExtendEntry(*a_obj, view, entry, true);
					CraftDisenchantData(*a_obj, entry);
				}
				break;
			}
			case kFilter_EffectWeapon: case kFilter_EffectArmor: {
				auto* enchantment = static_cast<TESForm*>(a_self->data);
				if (enchantment) { CommonItemData(*a_obj, enchantment); MagicItemData(*a_obj, view, enchantment); }
				break;
			}
			default: break;
			}
		}
		// 元の call の代わりに、サブメニュー(edi)を引数に足して呼ぶ。SetData は thiscall(引数 1 つ)、こちらは __fastcall(引数 2 つ)で、どちらも呼ばれた側が片付ける。
		__declspec(naked) void EnchantSetData_Entry()
		{
			__asm {
				push edi
				call EnchantSetDataHook
				jmp dword ptr [g_enchantReturn]
			}
		}

		// ---- 鍛冶、作成、錬金(元の cdecl 関数を呼んだあとに足す)----
		constexpr std::uintptr_t kSmithingSetData = 0x00856650, kCraftingSetData = 0x0084CD40, kAlchemySetData = 0x0084D560;
		void __cdecl SmithingSetDataHook(GFxValue* a_obj, InventoryEntryData** a_entry, UInt8* a_menu)
		{
			FuncAt<void(__cdecl*)(GFxValue*, InventoryEntryData**, UInt8*)>(kSmithingSetData)(a_obj, a_entry, a_menu);
			if (!ExtendDataRequested() || !a_obj || !a_entry || !*a_entry || !a_menu) return;
			if (auto* view = ReadAt<GFxMovieView*>(a_menu, 0x0C)) ExtendEntry(*a_obj, view, *a_entry, true);
		}
		struct ConstructibleEntry { UInt8* object; UInt32 filterFlag; };  // BGSConstructibleObject: createdObject +24
		void __cdecl CraftingSetDataHook(GFxValue* a_obj, ConstructibleEntry* a_entry, UInt8* a_menu)
		{
			FuncAt<void(__cdecl*)(GFxValue*, ConstructibleEntry*, UInt8*)>(kCraftingSetData)(a_obj, a_entry, a_menu);
			if (!ExtendDataRequested() || !a_obj || !a_entry || !a_entry->object || !a_menu) return;
			auto* view = ReadAt<GFxMovieView*>(a_menu, 0x0C);
			auto* form = ReadAt<TESForm*>(a_entry->object, 0x24);
			if (!view || !form) return;
			InventoryEntryData entry{ form, nullptr, 0 };
			ExtendEntry(*a_obj, view, &entry, true);
		}
		struct AlchemyEntry { InventoryEntryData* data; UInt32 filterFlag; UInt8 bEquipped; UInt8 bEnabled; UInt16 pad; };
		void __cdecl AlchemySetDataHook(GFxValue* a_obj, AlchemyEntry* a_entry, UInt8* a_menu)
		{
			FuncAt<void(__cdecl*)(GFxValue*, AlchemyEntry*, UInt8*)>(kAlchemySetData)(a_obj, a_entry, a_menu);
			if (!ExtendDataRequested() || !a_obj || !a_entry || !a_entry->data || !a_menu) return;
			auto* view = ReadAt<GFxMovieView*>(a_menu, 0x0C);
			auto* entry = a_entry->data;
			if (!view || !entry->type) return;
			CommonItemData(*a_obj, entry->type);
			ItemInfoData(*a_obj, entry);
			MagicItemData(*a_obj, view, entry->type);
		}

		// ---- 錬金の分類(SetCategoriesList の引数を書き換える: 旧「通し番号」を、有益・有害・その他の区分にする)----
		enum : UInt32 { kAlchemy_None = 0, kAlchemy_Any = 1, kAlchemy_Beneficial = 2, kAlchemy_Harmful = 4, kAlchemy_Other = 8 };
		struct AlchemyEffectCategory { UInt32 formId; UInt32 unk04; };
		constexpr std::uintptr_t kObjectInterfaceInvoke = 0x00922ED0;
		constexpr std::uintptr_t kAlchemyCategoryBase = 0x0084F7A0, kAlchemyCategoryReturn = kAlchemyCategoryBase + 0x4F8;
		std::uintptr_t g_alchemyCategoryReturn = kAlchemyCategoryReturn;

		void AlchemyCategoryArgs(AlchemyEffectCategory* a_effects, GFxValue* a_args, UInt32 a_numArgs)
		{
			// 引数は 3 つで 1 組(名前、区分、...)。最初の組は「材料」なので飛ばす。
			AlchemyEffectCategory* cur = a_effects;
			for (UInt32 i = 3 + 1; i < a_numArgs; i += 3, ++cur) {
				UInt32 flag = kAlchemy_None;
				TESForm* form = LookupFormByID(cur->formId);
				if (form && form->formType == kFormType_EffectSetting) {
					const bool detrimental = (Effect::Flags(form) & Effect::kFlag_Detrimental) != 0;
					switch (Effect::Archetype(form)) {
					case 0: case 5: case 33: flag = detrimental ? kAlchemy_Harmful : kAlchemy_Beneficial; break;  // ValueMod, DualValueMod, PeakValueMod
					case 4: case 3: case 11: case 26: case 27: case 28: case 2: flag = kAlchemy_Beneficial; break;  // Absorb, CureDisease, Invisibility, CureParalysis, CureAddiction, CurePoison, Dispel
					case 8: case 6: case 7: case 20: flag = kAlchemy_Harmful; break;  // Frenzy, Calm, Demoralize, Paralysis
					default: flag = kAlchemy_Other; break;
					}
				}
				a_args[i].SetNumber(flag);
			}
		}
		bool __fastcall AlchemyInvokeHook(void* a_self, void*, AlchemyEffectCategory* a_effects, void* a_obj, GFxValue* a_result, const char* a_name, GFxValue* a_args, UInt32 a_numArgs, bool a_isDisplayObj)
		{
			if (ExtendAlchemyCategoriesRequested()) AlchemyCategoryArgs(a_effects, a_args, a_numArgs);
			return (reinterpret_cast<Dummy*>(a_self)->*MemberFn<bool (Dummy::*)(void*, GFxValue*, const char*, GFxValue*, UInt32, bool)>(kObjectInterfaceInvoke))(a_obj, a_result, a_name, a_args, a_numArgs, a_isDisplayObj);
		}
		__declspec(naked) void AlchemyCategoryArgs_Entry()
		{
			__asm {
				mov ebx, [esp + 0xD8 - 0x4C]  // formId の並び
				push ebx
				xor ebx, ebx  // 元は 0
				call AlchemyInvokeHook
				jmp dword ptr [g_alchemyCategoryReturn]
			}
		}

		// ---- コンテナの分類(SKSE の Hook_ContainerMode: 0x0084B4C0+0x45 の cmp [01B3E6FC],3 / jne)----
		constexpr std::uintptr_t kContainerModeBase = 0x0084B4C0;
		std::uintptr_t g_containerCategories = kContainerModeBase + 0x4E, g_containerNoCategories = kContainerModeBase + 0x63;
		__declspec(naked) void ContainerMode_Entry()
		{
			__asm {
				cmp g_forceContainerCategorization, 0
				jnz useCategories
				cmp dword ptr ds:[0x01B3E6FC], 3
				jz useCategories
				jmp dword ptr [g_containerNoCategories]
			useCategories:
				jmp dword ptr [g_containerCategories]
			}
		}

		// ---- マップのマウスホイール(SKSE の Hook_MapMenuMouseWheel: 0x00899FD0+0x169 の pop edi/pop esi/pop ebp/mov al,1/pop ebx)----
		constexpr std::uintptr_t kMapWheelBase = 0x00899FD0;
		std::uintptr_t g_mapWheelReturn = kMapWheelBase + 0x16F;
		__declspec(naked) void MapMenuMouseWheel_Entry()
		{
			__asm {
				mov al, g_disableMapMenuMouseWheel
				pop edi
				pop esi
				pop ebp
				pop ebx
				jmp dword ptr [g_mapWheelReturn]
			}
		}

		// 指定の場所の先頭のバイト列(a_expectLen バイト)を確かめてから、a_len バイトを jmp(E9)と nop で置き換える。
		bool WriteJump(std::uintptr_t a_site, const unsigned char* a_expect, std::size_t a_expectLen, std::size_t a_len, void (*a_target)(), const char* a_tag)
		{
			auto* p = reinterpret_cast<unsigned char*>(a_site);
			if (std::memcmp(p, a_expect, a_expectLen) != 0) {
				g_log("%s=FAIL (bytes at %08X: %02X %02X %02X %02X %02X differ from the expected ones)", a_tag, static_cast<unsigned>(a_site), p[0], p[1], p[2], p[3], p[4]);
				return false;
			}
			DWORD old;
			if (!VirtualProtect(p, a_len, PAGE_EXECUTE_READWRITE, &old)) { g_log("%s=FAIL VirtualProtect %lu", a_tag, GetLastError()); return false; }
			p[0] = 0xE9;
			*reinterpret_cast<std::int32_t*>(p + 1) = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(a_target) - (a_site + 5));
			for (std::size_t i = 5; i < a_len; ++i) p[i] = 0x90;
			VirtualProtect(p, a_len, old, &old);
			FlushInstructionCache(GetCurrentProcess(), p, a_len);
			g_log("%s=PASS site=%08X", a_tag, static_cast<unsigned>(a_site));
			return true;
		}
	}

	void SetForceContainerCategorization(bool a_on) { g_forceContainerCategorization = a_on ? 1 : 0; }
	void SetMapMenuMouseWheel(bool a_on) { g_disableMapMenuMouseWheel = a_on ? 0 : 1; }

	bool InstallExtendData(void (*a_log)(const char*, ...))
	{
		g_log = a_log;
		bool ok = true;
		ok &= hook::WriteCall(0x008433B0 + 0x49, kStandardItemDataCtor, reinterpret_cast<std::uintptr_t>(&StandardItemDataCtorHook), "EXTEND_ITEM_HOOK", a_log);
		ok &= hook::WriteCall(0x008742E0 + 0x49, kMagicItemDataCtor, reinterpret_cast<std::uintptr_t>(&MagicItemDataCtorHook), "EXTEND_MAGIC_HOOK", a_log);

		static const unsigned char favItem[] = { 0xFF, 0xD0, 0x8B, 0xCE, 0xE8 };            // call eax / mov ecx,esi / call ...
		static const unsigned char favMagic[] = { 0xFF, 0xD2, 0x55, 0xE8 };                 // call edx / push ebp / call GetName
		static const unsigned char favVampire[] = { 0xFF, 0xD2, 0x56, 0xE8 };               // call edx / push esi / call GetName
		ok &= WriteJump(kFavItemBase + 0x96, favItem, sizeof(favItem), 9, &FavSetItemData_Entry, "EXTEND_FAV_ITEM_HOOK");
		ok &= WriteJump(kFavMagicBase + 0x41, favMagic, sizeof(favMagic), 8, &FavSetMagicData_Entry, "EXTEND_FAV_MAGIC_HOOK");
		ok &= WriteJump(kFavVampireBase + 0x64, favVampire, sizeof(favVampire), 8, &FavSetVampireData_Entry, "EXTEND_FAV_VAMPIRE_HOOK");

		{
			const auto* p = reinterpret_cast<const unsigned char*>(kEnchantBase + 0x9D);
			const auto target = kEnchantBase + 0x9D + 5 + *reinterpret_cast<const std::int32_t*>(p + 1);
			if (p[0] == 0xE8 && target == kEnchantSetData) {
				static const unsigned char call[] = { 0xE8 };
				ok &= WriteJump(kEnchantBase + 0x9D, call, 1, 5, &EnchantSetData_Entry, "EXTEND_ENCHANT_HOOK");
			} else {
				a_log("EXTEND_ENCHANT_HOOK=FAIL (site %08X is not a call to %08X)", static_cast<unsigned>(kEnchantBase + 0x9D), static_cast<unsigned>(kEnchantSetData));
				ok = false;
			}
		}
		ok &= hook::WriteCall(0x00856C40 + 0x9D, kSmithingSetData, reinterpret_cast<std::uintptr_t>(&SmithingSetDataHook), "EXTEND_SMITHING_HOOK", a_log);
		ok &= hook::WriteCall(0x0084E130 + 0x9D, kCraftingSetData, reinterpret_cast<std::uintptr_t>(&CraftingSetDataHook), "EXTEND_CRAFTING_HOOK", a_log);
		ok &= hook::WriteCall(0x0084E540 + 0xA0, kAlchemySetData, reinterpret_cast<std::uintptr_t>(&AlchemySetDataHook), "EXTEND_ALCHEMY_HOOK", a_log);
		{
			const auto* p = reinterpret_cast<const unsigned char*>(kAlchemyCategoryBase + 0x4F3);
			const auto target = kAlchemyCategoryBase + 0x4F3 + 5 + *reinterpret_cast<const std::int32_t*>(p + 1);
			if (p[0] == 0xE8 && target == kObjectInterfaceInvoke) {
				static const unsigned char call[] = { 0xE8 };
				ok &= WriteJump(kAlchemyCategoryBase + 0x4F3, call, 1, 5, &AlchemyCategoryArgs_Entry, "EXTEND_ALCHEMY_CATEGORY_HOOK");
			} else {
				a_log("EXTEND_ALCHEMY_CATEGORY_HOOK=FAIL (site %08X is not a call to %08X)", static_cast<unsigned>(kAlchemyCategoryBase + 0x4F3), static_cast<unsigned>(kObjectInterfaceInvoke));
				ok = false;
			}
		}
		static const unsigned char containerMode[] = { 0x83, 0x3D, 0xFC, 0xE6, 0xB3, 0x01, 0x03, 0x75, 0x15 };  // cmp [01B3E6FC],3 / jne +15
		ok &= WriteJump(kContainerModeBase + 0x45, containerMode, sizeof(containerMode), 9, &ContainerMode_Entry, "CONTAINER_CATEGORY_HOOK");
		static const unsigned char mapWheel[] = { 0x5F, 0x5E, 0x5D, 0xB0, 0x01, 0x5B };  // pop edi / pop esi / pop ebp / mov al,1 / pop ebx
		ok &= WriteJump(kMapWheelBase + 0x169, mapWheel, sizeof(mapWheel), 6, &MapMenuMouseWheel_Entry, "MAP_WHEEL_HOOK");
		a_log("EXTEND_DATA_HOOKS=%s", ok ? "PASS" : "FAIL");
		return ok;
	}
}
