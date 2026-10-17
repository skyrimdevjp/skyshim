// MOD(Schlongs of Skyrim、Enhanced Character Edit、SexLab、XP32 Maximum Skeleton Extended、SkyUI など)が使う、SKSE 追加の Papyrus 関数(Skyrim LE)。
// どの関数が要るかは、有効な MOD の .pex(BSA の中も)の文字列と、SKSE 1.7.3 の .psc の native 関数を突き合わせて決めた(docs\PROBLEMS.md の問題 67)。
// 働きは SKSE 1.7.3 の Papyrus*.cpp と同じにする(コードは写さず、同じ結果になるように書く)。構造体の位置は SKSE 1.7.3 の Game*.h のもの。
// 位置の確かめにくいもの(種族のエディター ID)は、データの読み込みのあと、バニラのフォームで確かめる(SelfCheck)。
#include "register.h"
#include "native.h"
#include "../events/events.h"
#include "../game/forms.h"
#include "../game/ui.h"
#include "../mainthread.h"
#include "../plugins/plugin_host.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace skyshim::le::papyrus
{
	namespace
	{
		void (*g_log)(const char*, ...) = nullptr;

		// ---- Papyrus の型(フォームの種類の番号。SKSE の kTypeID と同じ)----
		template <UInt32 N> struct FormT : TESForm { enum : UInt32 { kTypeID = N }; };
		using KeywordF = FormT<0x04>;
		using HeadPartF = FormT<0x0C>;
		using RaceF = FormT<0x0E>;
		using EffectSettingF = FormT<0x12>;
		using EnchantmentF = FormT<0x15>;
		using SpellF = FormT<0x16>;
		using ScrollF = FormT<0x17>;
		using ArmorF = FormT<0x1A>;
		using BookF = FormT<0x1B>;
		using IngredientF = FormT<0x1E>;
		using WeaponF = FormT<0x29>;
		using AmmoF = FormT<0x2A>;
		using NPCF = FormT<0x2B>;  // ActorBase
		using PotionF = FormT<0x2E>;
		using RefF = FormT<0x3D>;  // ObjectReference
		using QuestF = FormT<0x4D>;
		using FormListF = FormT<0x5B>;
		using VoiceTypeF = FormT<0x62>;
		using ArmorAddonF = FormT<0x66>;
		using ShoutF = FormT<0x77>;
		using EquipSlotF = FormT<0x78>;
		using ColorFormF = FormT<0x85>;

		// フォームではないが、Papyrus ではフォームと同じく扱うもの。
		struct AliasObj  // BGSBaseAlias(+04 名前、+08 クエスト、+0C ID、+10 フラグ)
		{
			enum : UInt32 { kTypeID = 0x88 };
			void**        vtbl;
			BSFixedString name;
			TESForm*      owner;
			UInt32        aliasId;
			UInt32        flags;
		};
		struct EffectObj { enum : UInt32 { kTypeID = 0x8B }; };  // ActiveEffect(ActiveMagicEffect)

		template <class T> T&   At(void* a_base, std::uintptr_t a_offset) { return *reinterpret_cast<T*>(reinterpret_cast<std::uintptr_t>(a_base) + a_offset); }
		template <class T> T    VCall(void* a_obj, UInt32 a_index) { return (reinterpret_cast<Dummy*>(a_obj)->*MemberFn<T (Dummy::*)()>(reinterpret_cast<std::uintptr_t>((*reinterpret_cast<void***>(a_obj))[a_index])))(); }
		bool                    IEquals(const char* a, const char* b) { return a && b && _stricmp(a, b) == 0; }

		// ---- DataHandler(0x012E2CB8): 種類ごとの tArray は 0x08 + 種類 × 0x0C。読み込んだ esp/esm は +0x69C 数、+0x6A0 の配列 ----
		UInt8* TheDataHandler() { return *reinterpret_cast<UInt8**>(0x012E2CB8); }
		const tArray<TESForm*>* FormArray(UInt32 a_formType)
		{
			auto* dh = TheDataHandler();
			return dh ? reinterpret_cast<const tArray<TESForm*>*>(dh + 0x08 + a_formType * 0x0C) : nullptr;
		}
		UInt32 LoadedModCount() { auto* dh = TheDataHandler(); return dh ? At<UInt32>(dh, 0x69C) : 0; }
		const char* LoadedModName(UInt32 a_index)
		{
			auto* dh = TheDataHandler();
			if (!dh || a_index >= LoadedModCount() || a_index >= 0xFF) return nullptr;
			void* mod = reinterpret_cast<void**>(dh + 0x6A0)[a_index];
			return mod ? ModInfo::Name(mod) : nullptr;
		}
		SInt32 ModIndexOf(const char* a_name)
		{
			for (UInt32 i = 0; i < LoadedModCount(); ++i)
				if (IEquals(LoadedModName(i), a_name)) return static_cast<SInt32>(i);
			return 255;
		}

		// ---- 種類の共通の部品 ----
		// TESSpellList(+04 のデータ: 呪文の配列、?, シャウトの配列、呪文の数 …)
		UInt32   SpellCount(void* a_list) { auto* d = At<UInt8*>(a_list, 0x04); return d ? At<UInt32>(d, 0x0C) : 0; }
		TESForm* NthSpell(void* a_list, UInt32 n) { auto* d = At<UInt8*>(a_list, 0x04); return (d && n < At<UInt32>(d, 0x0C)) ? At<TESForm**>(d, 0x00)[n] : nullptr; }
		void*    SpellListOf(TESForm* f, std::uintptr_t a_offset) { return reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(f) + a_offset); }

		bool HasKeyword(TESForm* a_form, TESForm* a_keyword)
		{
			const auto* kw = KeywordFormOf(a_form);
			if (!kw || !a_keyword) return false;
			for (UInt32 i = 0; i < kw->numKeywords; ++i)
				if (kw->keywords[i] == a_keyword) return true;
			return false;
		}

		// ================= SKSE =================
		SInt32 GetPluginVersion(StaticFunctionTag*, std::string a_name) { return plugins::PluginVersion(a_name.c_str()); }

		// ================= Game =================
		SInt32      GetModCount(StaticFunctionTag*) { return static_cast<SInt32>(LoadedModCount()); }
		SInt32      GetModByName(StaticFunctionTag*, std::string a_name) { return ModIndexOf(a_name.c_str()); }
		std::string GetModName(StaticFunctionTag*, SInt32 a_index) { const char* n = a_index >= 0 ? LoadedModName(static_cast<UInt32>(a_index)) : nullptr; return n ? n : ""; }
		SInt32      GetCameraState(StaticFunctionTag*) { return events::CameraState(); }
		RefF*       GetCurrentCrosshairRef(StaticFunctionTag*) { return static_cast<RefF*>(events::CrosshairRef()); }

		// プレイヤーの髪の色を 3D に反映する(SKSE の Actor::UpdateHairColor。色は 0〜128 を 0.0〜1.0 にする)。
		void UpdateHairColor(StaticFunctionTag*)
		{
			mainthread::PostGame([] {
				auto* player = ThePlayer();
				TESForm* npc = player ? player->BaseForm() : nullptr;
				if (!npc || npc->formType != 0x2B) return;
				auto* head = At<UInt8*>(npc, 0x110);
				TESForm* color = head ? At<TESForm*>(head, 0x00) : nullptr;
				if (!color) return;
				float rgba[4] = { At<UInt8>(color, 0x1C) / 128.0f, At<UInt8>(color, 0x1D) / 128.0f, At<UInt8>(color, 0x1E) / 128.0f, 0.0f };
				float* p = rgba;
				void* model = (reinterpret_cast<Dummy*>(player)->*MemberFn<void* (Dummy::*)(UInt32)>(reinterpret_cast<std::uintptr_t>(player->vtbl[0x6F])))(0);
				if (model) FuncAt<UInt32(__cdecl*)(void*, float**)>(0x005A9890)(model, &p);
			});
		}

		// ================= Quest / Alias =================
		// クエストのエディター ID(TESQuest +13C の BSString)。
		const char* QuestEditorID(TESForm* q) { return At<const char*>(q, 0x13C); }
		const tArray<AliasObj*>& Aliases(TESForm* q) { return At<tArray<AliasObj*>>(q, 0x30); }

		QuestF* GetQuest(StaticFunctionTag*, std::string a_id)
		{
			if (const auto* arr = FormArray(0x4D))
				for (UInt32 i = 0; i < arr->count; ++i)
					if (auto* q = arr->entries[i]; q && IEquals(QuestEditorID(q), a_id.c_str())) return static_cast<QuestF*>(q);
			return nullptr;
		}
		std::string QuestGetID(QuestF* q) { const char* s = QuestEditorID(q); return s ? s : ""; }
		SInt32      GetNumAliases(QuestF* q) { return static_cast<SInt32>(Aliases(q).count); }
		AliasObj*   GetNthAlias(QuestF* q, SInt32 n) { const auto& a = Aliases(q); return (n >= 0 && static_cast<UInt32>(n) < a.count) ? a.entries[n] : nullptr; }
		AliasObj*   GetAliasByName(QuestF* q, std::string a_name)
		{
			const auto& a = Aliases(q);
			for (UInt32 i = 0; i < a.count; ++i)
				if (a.entries[i] && IEquals(a.entries[i]->name.data, a_name.c_str())) return a.entries[i];
			return nullptr;
		}
		std::vector<AliasObj*> GetAliases(QuestF* q)
		{
			const auto& a = Aliases(q);
			return std::vector<AliasObj*>(a.entries, a.entries + a.count);
		}
		std::string AliasGetName(AliasObj* a) { return a->name.data ? a->name.data : ""; }
		SInt32      AliasGetId(AliasObj* a) { return static_cast<SInt32>(a->aliasId); }

		// ================= Race =================
		// TESRace のエディター ID(StringCache::Ref)の位置。SKSE のヘッダーの並びから数えると 0x1CC だが、実際は 0x1D0
		// (2026-10-12、NordRace で確かめた)。念のため、データの読み込みのあとに NordRace で探し直す(FindRaceEditorIdOffset)。
		std::uintptr_t g_raceEditorIdOffset = 0x1D0;
		const char* RaceEditorID(TESForm* r) { return At<const char*>(r, g_raceEditorIdOffset); }

		RaceF* GetRace(StaticFunctionTag*, std::string a_id)
		{
			if (const auto* arr = FormArray(0x0E))
				for (UInt32 i = 0; i < arr->count; ++i)
					if (auto* r = arr->entries[i]; r && IEquals(RaceEditorID(r), a_id.c_str())) return static_cast<RaceF*>(r);
			return nullptr;
		}
		bool     IsRaceFlagSet(RaceF* r, SInt32 a_flag) { return (At<UInt32>(r, 0x80 + 0x20) & static_cast<UInt32>(a_flag)) == static_cast<UInt32>(a_flag); }
		SInt32   RaceGetSpellCount(RaceF* r) { return static_cast<SInt32>(SpellCount(SpellListOf(r, 0x28))); }
		SpellF*  RaceGetNthSpell(RaceF* r, SInt32 n) { return n < 0 ? nullptr : static_cast<SpellF*>(NthSpell(SpellListOf(r, 0x28), n)); }

		// ================= Actor =================
		// 追加された呪文(Actor +FC: 確保数(最上位ビットが立つと 1 個だけの埋め込み)、配列か 1 個、数)。
		SInt32 ActorGetSpellCount(Actor* a) { return static_cast<SInt32>(At<UInt32>(a, 0x104)); }
		SpellF* ActorGetNthSpell(Actor* a, SInt32 n)
		{
			if (n < 0 || static_cast<UInt32>(n) >= At<UInt32>(a, 0x104)) return nullptr;
			if (At<UInt32>(a, 0xFC) & 0x80000000) return n == 0 ? At<SpellF*>(a, 0x100) : nullptr;
			auto** spells = At<SpellF**>(a, 0x100);
			return spells ? spells[n] : nullptr;
		}
		bool IsSwimming(Actor* a) { return (At<UInt32>(a, 0x64 + 0x04) & 0x400) != 0; }  // ActorState +04 の kState_Swimming
		// SKSE と同じく、Character だけ。Character::QueueNiNodeUpdate(0x00730EE0)。false で、武器を自動でしまわない。
		void QueueNiNodeUpdate(Actor* a)
		{
			if (a->formType != kFormType_Character) return;
			(reinterpret_cast<Dummy*>(a)->*MemberFn<void (Dummy::*)(bool)>(0x00730EE0))(false);
		}
		// 表情の上書きを消す(SKSE の BSTaskPool::UpdateExpression の Reset と同じ)。メインスレッドで行う。
		void ResetExpressionOverrides(Actor* a)
		{
			const UInt32 formID = a->formID;
			mainthread::PostGame([formID] {
				auto* actor = LookupFormByID(formID);
				if (!actor || actor->formType != kFormType_Character) return;
				void* anim = VCall<void*>(actor, 0x63);  // GetFaceGenAnimationData
				if (!anim) return;
				At<UInt8>(anim, 0x1A6) = 0;  // overrideFlag
				(reinterpret_cast<Dummy*>(anim)->*MemberFn<void (Dummy::*)(float, UInt8, UInt8, UInt8, UInt8)>(0x0059E320))(1.0f, 1, 1, 0, 0);
				if (auto* faceGen = *reinterpret_cast<UInt8**>(0x012E3538)) At<UInt8>(faceGen, 0x3C) = 1;  // isReset
			});
		}
		// 表情の 1 つの値を書き換える(SKSE の BSTaskPool::UpdateExpression と同じ)。メインスレッドで行う。
		// BSFaceGenAnimationData +10 の BSFaceGenKeyframeMultiple[12](0x18 バイトずつ。+0C 値の配列、+10 数、+14 isUpdated)。
		// 種類は 2 = modifier(目や眉)、3 = phoneme(口の形)。
		void UpdateExpression(Actor* a, UInt32 a_type, SInt32 a_index, float a_value)
		{
			if (a_index < 0) return;
			const UInt32 formID = a->formID;
			mainthread::PostGame([formID, a_type, a_index, a_value] {
				auto* actor = LookupFormByID(formID);
				if (!actor || actor->formType != kFormType_Character) return;
				auto* anim = VCall<UInt8*>(actor, 0x63);  // GetFaceGenAnimationData
				if (!anim) return;
				if (auto* faceGen = *reinterpret_cast<UInt8**>(0x012E3538)) At<UInt8>(faceGen, 0x3C) = 0;  // isReset
				UInt8* keyframe = anim + 0x10 + a_type * 0x18;
				auto* values = At<float*>(keyframe, 0x0C);
				if (!values || static_cast<UInt32>(a_index) >= At<UInt32>(keyframe, 0x10)) return;
				values[a_index] = a_value;
				At<UInt8>(keyframe, 0x14) = 0;  // isUpdated(0 で更新を求める)
				if (void* face = VCall<void*>(actor, 0x61))  // GetFaceGenNiNode
					FuncAt<UInt32(__cdecl*)(void*)>(0x005AA210)(face);  // UpdateModelFace
			});
		}
		void SetExpressionPhoneme(Actor* a, SInt32 i, float v) { UpdateExpression(a, 3, i, v); }
		void SetExpressionModifier(Actor* a, SInt32 i, float v) { UpdateExpression(a, 2, i, v); }
		// 座っている家具(ActorProcessManager +04 の MiddleProcess +138 のハンドル)。SKSE と同じく LookupREFRByHandle(0x004A9180)で引く。
		// この関数は参照の数を 1 つ増やす。SKSE 1.7.3 も戻さないので、同じにする(家具はセルに置かれていて、消えることはない)。
		RefF* GetFurnitureReference(Actor* a)
		{
			auto* process = At<UInt8*>(a, 0x88);
			auto* middle = process ? At<UInt8*>(process, 0x04) : nullptr;
			if (!middle) return nullptr;
			UInt32 handle = At<UInt32>(middle, 0x138);
			if (handle == 0 || handle == *reinterpret_cast<UInt32*>(0x01310630)) return nullptr;  // g_invalidRefHandle
			TESForm* ref = nullptr;
			FuncAt<bool(__cdecl*)(UInt32*, TESForm**)>(0x004A9180)(&handle, &ref);
			return static_cast<RefF*>(ref);
		}
		void SheatheWeapon(Actor* a) { (reinterpret_cast<Dummy*>(a)->*MemberFn<void (Dummy::*)(bool)>(reinterpret_cast<std::uintptr_t>(a->vtbl[0xA5])))(false); }

		// ================= ActorBase(TESNPC)=================
		// +40 声の種類、+64 TESSpellList、+110 頭のデータ(髪の色、…)、+128 身長、+15C 顔の変形(選択肢 19 個の後ろにプリセット 4 個)。
		SInt32 GetFacePreset(NPCF* n, SInt32 i)
		{
			auto* morph = At<UInt8*>(n, 0x15C);
			return (morph && i >= 0 && i < 4) ? static_cast<SInt32>(reinterpret_cast<UInt32*>(morph + 0x4C)[i]) : 0;
		}
		void SetFacePreset(NPCF* n, SInt32 v, SInt32 i)
		{
			auto* morph = At<UInt8*>(n, 0x15C);
			if (morph && i >= 0 && i < 4) reinterpret_cast<UInt32*>(morph + 0x4C)[i] = static_cast<UInt32>(v);
		}
		ColorFormF* GetHairColor(NPCF* n) { auto* head = At<UInt8*>(n, 0x110); return head ? At<ColorFormF*>(head, 0x00) : nullptr; }
		void SetHairColor(NPCF* n, ColorFormF* c) { auto* head = At<UInt8*>(n, 0x110); if (head && c) At<ColorFormF*>(head, 0x00) = c; }
		float       GetHeight(NPCF* n) { return At<float>(n, 0x128); }
		SInt32      NPCGetSpellCount(NPCF* n) { return static_cast<SInt32>(SpellCount(SpellListOf(n, 0x64))); }
		SpellF*     NPCGetNthSpell(NPCF* n, SInt32 i) { return i < 0 ? nullptr : static_cast<SpellF*>(NthSpell(SpellListOf(n, 0x64), i)); }
		VoiceTypeF* GetVoiceType(NPCF* n) { return At<VoiceTypeF*>(n, 0x40); }

		// ================= ActiveMagicEffect =================
		float GetTimeElapsed(EffectObj* e) { return ActiveEffect::Elapsed(e); }
		float GetDuration(EffectObj* e) { return ActiveEffect::Duration(e); }
		float GetMagnitude(EffectObj* e) { return ActiveEffect::Magnitude(e); }

		// ================= Armor / ArmorAddon / Ammo / ColorForm =================
		// 部位のマスク: 防具は +E0 の BGSBipedObjectForm の +04、ArmorAddon は +1C の同じ部品の +04。
		SInt32 ArmorAddSlot(ArmorF* a, SInt32 s) { return static_cast<SInt32>(At<UInt32>(a, 0xE4) |= static_cast<UInt32>(s)); }
		SInt32 ArmorRemoveSlot(ArmorF* a, SInt32 s) { return static_cast<SInt32>(At<UInt32>(a, 0xE4) &= ~static_cast<UInt32>(s)); }
		SInt32 GetMaskForSlot(StaticFunctionTag*, SInt32 s) { return (s < 29 || s > 61) ? 0 : static_cast<SInt32>(1u << (s - 30)); }
		SInt32 AddonGetSlotMask(ArmorAddonF* a) { return static_cast<SInt32>(At<UInt32>(a, 0x20)); }
		void   AddonSetSlotMask(ArmorAddonF* a, SInt32 m) { At<UInt32>(a, 0x20) = static_cast<UInt32>(m); }
		SInt32 AddonAddSlot(ArmorAddonF* a, SInt32 s) { return static_cast<SInt32>(At<UInt32>(a, 0x20) |= static_cast<UInt32>(s)); }
		SInt32 AddonRemoveSlot(ArmorAddonF* a, SInt32 s) { return static_cast<SInt32>(At<UInt32>(a, 0x20) &= ~static_cast<UInt32>(s)); }
		bool   IsBolt(AmmoF* a) { return (Ammo::Flags(a) & 0x04) == 0; }  // kNotBolt が無ければボルト
		// 色(+1C から 赤、緑、青、α)。Papyrus では 0xAARRGGBB。
		SInt32 GetColor(ColorFormF* c) { return static_cast<SInt32>((UInt32(At<UInt8>(c, 0x1F)) << 24) | (UInt32(At<UInt8>(c, 0x1C)) << 16) | (UInt32(At<UInt8>(c, 0x1D)) << 8) | At<UInt8>(c, 0x1E)); }
		void   SetColor(ColorFormF* c, SInt32 v)
		{
			const UInt32 u = static_cast<UInt32>(v);
			At<UInt8>(c, 0x1C) = static_cast<UInt8>(u >> 16);
			At<UInt8>(c, 0x1D) = static_cast<UInt8>(u >> 8);
			At<UInt8>(c, 0x1E) = static_cast<UInt8>(u);
		}

		// ================= FormList(+14 の配列と、+20 のスクリプトで足したフォーム ID の配列)=================
		void AddForms(FormListF* l, std::vector<TESForm*> a_forms)
		{
			for (auto* f : a_forms)
				if (f) (reinterpret_cast<Dummy*>(l)->*MemberFn<void (Dummy::*)(TESForm*)>(0x004FB380))(f);  // AddFormToList
		}
		std::vector<TESForm*> ToArray(FormListF* l)
		{
			std::vector<TESForm*> out;
			const auto& forms = At<tArray<TESForm*>>(l, 0x14);
			for (UInt32 i = 0; i < forms.count; ++i) out.push_back(forms.entries[i]);
			if (auto* added = At<tArray<UInt32>*>(l, 0x20))
				for (UInt32 i = 0; i < added->count; ++i) out.push_back(LookupFormByID(added->entries[i]));
			return out;
		}

		// ================= GameData =================
		std::vector<TESForm*> GetAllAmmo(StaticFunctionTag*, std::string a_mod, std::vector<KeywordF*> a_keywords, bool a_playable)
		{
			std::vector<TESForm*> out;
			const SInt32 index = ModIndexOf(a_mod.c_str());
			const auto*  arr = FormArray(0x2A);
			if (index == 255 || !arr) return out;
			for (UInt32 i = 0; i < arr->count; ++i) {
				TESForm* ammo = arr->entries[i];
				if (!ammo || static_cast<SInt32>(ammo->formID >> 24) != index) continue;
				if (a_playable != VCall<bool>(ammo, 0x19)) continue;  // TESForm::IsPlayable
				bool ok = true;
				for (auto* k : a_keywords)
					if (k && !HasKeyword(ammo, k)) { ok = false; break; }
				if (ok) out.push_back(ammo);
			}
			return out;
		}

		// ================= Input / Math / StringUtil =================
		bool IsKeyPressed(StaticFunctionTag*, SInt32 a_key)
		{
			const auto keys = events::PressedKeys();
			return std::find(keys.begin(), keys.end(), a_key) != keys.end();
		}
		SInt32 GetNumKeysPressed(StaticFunctionTag*) { return static_cast<SInt32>(events::PressedKeys().size()); }
		SInt32 GetNthKeyPressed(StaticFunctionTag*, SInt32 n)
		{
			const auto keys = events::PressedKeys();
			return (n >= 0 && static_cast<std::size_t>(n) < keys.size()) ? keys[n] : -1;
		}
		float Log(StaticFunctionTag*, float a) { return std::log(a); }

		std::string Upper(std::string s) { for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }
		SInt32 Find(StaticFunctionTag*, std::string a_s, std::string a_find, SInt32 a_start)
		{
			const std::size_t start = a_start < 0 ? 0 : static_cast<std::size_t>(a_start);
			if (start >= a_s.size()) return -1;
			const auto pos = Upper(a_s).find(Upper(a_find), start);
			return pos == std::string::npos ? -1 : static_cast<SInt32>(pos);
		}
		// 区切りの文字(a_delim のどれか 1 文字。大文字と小文字は区別しない)で分ける。空の要素は作らない(SKSE と同じ)。
		std::vector<std::string> Split(StaticFunctionTag*, std::string a_s, std::string a_delim)
		{
			const std::string s = Upper(a_s), delims = Upper(a_delim);
			std::vector<std::string> out;
			auto start = s.find_first_not_of(delims);
			while (start != std::string::npos) {
				const auto end = s.find_first_of(delims, start);
				out.push_back(a_s.substr(start, end == std::string::npos ? std::string::npos : end - start));
				if (end == std::string::npos) break;
				start = s.find_first_not_of(delims, end);
			}
			return out;
		}
		std::string GetNthChar(StaticFunctionTag*, std::string a_s, SInt32 n) { return (n < 0 || static_cast<std::size_t>(n) >= a_s.size()) ? std::string() : std::string(1, a_s[n]); }

		// ================= ModEvent(Create で番号を返し、Push で引数を足し、Send で送る)=================
		// SKSE はこの番号のオブジェクトを co-save にも保存するが、ここでは保存しない(Create から Send までは、ふつう 1 つの関数の中で終わる)。
		std::mutex g_modEventMutex;
		std::map<SInt32, std::pair<std::string, std::vector<events::ModEventArg>>> g_pendingModEvents;
		SInt32 g_nextModEvent = 1;

		SInt32 ModEventCreate(StaticFunctionTag*, std::string a_name)
		{
			if (a_name.empty()) return 0;
			std::lock_guard l(g_modEventMutex);
			const SInt32 h = g_nextModEvent++;
			if (g_nextModEvent <= 0) g_nextModEvent = 1;
			g_pendingModEvents[h] = { a_name, {} };
			return h;
		}
		bool ModEventSend(StaticFunctionTag*, SInt32 a_handle)
		{
			std::pair<std::string, std::vector<events::ModEventArg>> evn;
			{
				std::lock_guard l(g_modEventMutex);
				auto it = g_pendingModEvents.find(a_handle);
				if (it == g_pendingModEvents.end()) return false;
				evn = std::move(it->second);
				g_pendingModEvents.erase(it);
			}
			events::SendCustomModEvent(evn.first, evn.second);
			return true;
		}
		void ModEventRelease(StaticFunctionTag*, SInt32 a_handle) { std::lock_guard l(g_modEventMutex); g_pendingModEvents.erase(a_handle); }
		void Push(SInt32 a_handle, events::ModEventArg a_arg)
		{
			std::lock_guard l(g_modEventMutex);
			auto it = g_pendingModEvents.find(a_handle);
			if (it != g_pendingModEvents.end()) it->second.second.push_back(std::move(a_arg));
		}
		void PushInt(StaticFunctionTag*, SInt32 h, SInt32 v) { events::ModEventArg a; a.kind = events::ModEventArg::kInt; a.i = v; Push(h, a); }
		void PushFloat(StaticFunctionTag*, SInt32 h, float v) { events::ModEventArg a; a.kind = events::ModEventArg::kFloat; a.f = v; Push(h, a); }
		void PushBool(StaticFunctionTag*, SInt32 h, bool v) { events::ModEventArg a; a.kind = events::ModEventArg::kBool; a.b = v; Push(h, a); }
		void PushString(StaticFunctionTag*, SInt32 h, std::string v) { events::ModEventArg a; a.kind = events::ModEventArg::kString; a.s = std::move(v); Push(h, a); }
		void PushForm(StaticFunctionTag*, SInt32 h, TESForm* v) { events::ModEventArg a; a.kind = events::ModEventArg::kForm; a.form = v; Push(h, a); }

		// ================= NetImmerse =================
		// 参照の 3D から名前でノードを探す(プレイヤーは一人称と三人称を選ぶ)。SKSE の ResolveNode と同じ。
		void* ResolveNode(TESForm* a_ref, BSFixedString& a_name, bool a_firstPerson)
		{
			if (!a_ref) return nullptr;
			void* node = VCall<void*>(a_ref, 0x70);  // GetNiNode
			if (a_ref == ThePlayer()) {
				if (auto* loaded = At<UInt8*>(a_ref, 0x44))  // loadedState
					node = a_firstPerson ? At<void*>(a_ref, 0x58C) : At<void*>(loaded, 0x20);
			}
			if (node && a_name.data && a_name.data[0])
				node = (reinterpret_cast<Dummy*>(node)->*MemberFn<void* (Dummy::*)(const char**)>(reinterpret_cast<std::uintptr_t>((*reinterpret_cast<void***>(node))[0x27])))(&a_name.data);
			return node;
		}
		bool  HasNode(StaticFunctionTag*, RefF* r, BSFixedString n, bool fp) { return ResolveNode(r, n, fp) != nullptr; }
		float GetNodeScale(StaticFunctionTag*, RefF* r, BSFixedString n, bool fp) { auto* o = ResolveNode(r, n, fp); return o ? At<float>(o, 0x50) : 0.0f; }  // m_localTransform.scale
		void  SetNodeScale(StaticFunctionTag*, RefF* r, BSFixedString n, float v, bool fp)
		{
			auto* o = ResolveNode(r, n, fp);
			if (!o) return;
			At<float>(o, 0x50) = v;
			// 世界の座標の更新はメインスレッドで(SKSE の BSTaskPool::UpdateWorldData と同じ)。消されないように参照を持つ。
			_InterlockedIncrement(&At<volatile long>(o, 0x04));
			mainthread::PostGame([o] {
				UInt32 ctx[2] = { 0, 0 };  // ControllerUpdateContext
				(reinterpret_cast<Dummy*>(o)->*MemberFn<void (Dummy::*)(void*)>(reinterpret_cast<std::uintptr_t>((*reinterpret_cast<void***>(o))[0x2D])))(ctx);
				if (_InterlockedDecrement(&At<volatile long>(o, 0x04)) == 0)
					(reinterpret_cast<Dummy*>(o)->*MemberFn<void (Dummy::*)()>(reinterpret_cast<std::uintptr_t>((*reinterpret_cast<void***>(o))[1])))();  // DeleteThis
			});
		}

		// ================= ObjectReference(入れ物の中身: 基本の中身と、変化の一覧を合わせる。SKSE の ExtraContainerInfo と同じ考え方)=================
		// TESContainer(TESNPC は +58、TESObjectCONT は +20): +04 項目の配列、+08 数。項目は 数、フォーム、追加のデータ。
		struct ContainerEntry { SInt32 count; TESForm* form; void* data; };
		// 中身のフォームを、SKSE と同じ順(基本の中身の順、次に変化の一覧で増えたもの)に並べる。数が 0 以下のものは除く。
		std::vector<TESForm*> ContainerForms(TESForm* a_ref)
		{
			std::vector<TESForm*> out;
			auto* refr = static_cast<TESObjectREFR*>(a_ref);
			std::vector<InventoryEntryData*> changes;
			if (auto* data = refr->ContainerData(); data && data->objList)
				data->objList->ForEach([&](InventoryEntryData* e) { changes.push_back(e); return true; });
			TESForm* base = refr->BaseForm();
			const std::uintptr_t off = !base ? 0 : base->formType == 0x2B ? 0x58 : base->formType == 0x1C ? 0x20 : 0;
			auto* entries = off ? At<ContainerEntry**>(base, off + 0x04) : nullptr;
			const UInt32 num = off ? At<UInt32>(base, off + 0x08) : 0;
			for (UInt32 i = 0; entries && i < num; ++i) {
				auto* e = entries[i];
				if (!e || !e->form || e->form->formType == 0x35) continue;  // 平均化リスト(TESLevItem)は数えない
				SInt32 count = e->count;
				for (auto& c : changes)
					if (c && c->type == e->form) { count += c->countDelta; c = nullptr; break; }
				if (count > 0) out.push_back(e->form);
			}
			for (auto* c : changes)
				if (c && c->type && c->countDelta > 0) out.push_back(c->type);
			return out;
		}
		SInt32   GetNumItems(RefF* r) { return static_cast<SInt32>(ContainerForms(r).size()); }
		TESForm* GetNthForm(RefF* r, SInt32 n) { const auto f = ContainerForms(r); return (n >= 0 && static_cast<std::size_t>(n) < f.size()) ? f[n] : nullptr; }
		std::vector<TESForm*> GetContainerForms(RefF* r) { return static_cast<TESObjectREFR*>(static_cast<TESForm*>(r))->ContainerData() ? ContainerForms(r) : std::vector<TESForm*>{}; }
		std::string GetDisplayName(RefF* r)
		{
			const char* n = (reinterpret_cast<Dummy*>(r)->*MemberFn<const char* (Dummy::*)()>(0x004DE820))();  // GetReferenceName
			return n ? n : "";
		}

		// ================= Weapon / Scroll / Book / HeadPart / Keyword / MagicEffect =================
		// 技能の番号(+E4。gameData +C0 の +24)。名前は ActorValueList(0x012E2BDC)の +04 の配列の ActorValueInfo の +30。
		std::string WeaponGetSkill(WeaponF* w)
		{
			auto* list = *reinterpret_cast<UInt8**>(0x012E2BDC);
			const UInt32 id = At<UInt32>(w, 0xE4);
			if (!list || id >= 164) return "";
			auto* info = reinterpret_cast<UInt8**>(list + 0x04)[id];
			const char* name = info ? At<const char*>(info, 0x30) : nullptr;
			return name ? name : "";
		}
		void WeaponSetSkill(WeaponF* w, std::string a_skill)
		{
			UInt32 id = FuncAt<UInt32(__cdecl*)(const char*)>(0x005AD5F0)(a_skill.c_str());  // LookupActorValueByName
			At<UInt32>(w, 0xE4) = id >= 164 ? 255 : id;
		}
		EquipSlotF* WeaponGetEquipType(WeaponF* w) { return static_cast<EquipSlotF*>(EquipSlotOf(EquipTypeOf(w))); }
		EquipSlotF* ScrollGetEquipType(ScrollF* s) { return static_cast<EquipSlotF*>(EquipSlotOf(EquipTypeOf(s))); }
		SInt32 BookGetSkill(BookF* b)
		{
			const UInt8 flags = Book::Flags(b);
			if (flags & Book::kType_Spell) return 0;
			return (flags & Book::kType_Skill) ? static_cast<SInt32>(Book::TeachesSkill(b)) : 0;
		}
		SInt32      HeadPartGetType(HeadPartF* h) { return static_cast<SInt32>(At<UInt32>(h, 0x3C)); }
		std::string KeywordGetString(KeywordF* k) { const char* s = KeywordText(k); return s ? s : ""; }
		KeywordF*   GetKeyword(StaticFunctionTag*, std::string a_id)
		{
			if (const auto* arr = FormArray(0x04))
				for (UInt32 i = 0; i < arr->count; ++i)
					if (auto* k = arr->entries[i]; k && IEquals(KeywordText(k), a_id.c_str())) return static_cast<KeywordF*>(k);
			return nullptr;
		}
		SInt32 GetSkillLevel(EffectSettingF* e) { return static_cast<SInt32>(Effect::Level(e)); }

		// ================= 魔法(Spell、Enchantment、Ingredient、Potion、Scroll。MagicItem +34 の効果の一覧)=================
		EffectItem* NthEffect(TESForm* m, SInt32 n)
		{
			const auto& list = MagicItem::Effects(m);
			return (n >= 0 && static_cast<UInt32>(n) < list.count) ? list.entries[n] : nullptr;
		}
		template <class T> SInt32 GetNumEffects(T* m) { return static_cast<SInt32>(MagicItem::Effects(m).count); }
		template <class T> float  GetNthEffectMagnitude(T* m, SInt32 n) { auto* e = NthEffect(m, n); return e ? e->magnitude : 0.0f; }
		template <class T> void   SetNthEffectMagnitude(T* m, SInt32 n, float v) { if (auto* e = NthEffect(m, n)) e->magnitude = v; }
		template <class T> SInt32 GetNthEffectArea(T* m, SInt32 n) { auto* e = NthEffect(m, n); return e ? static_cast<SInt32>(e->area) : 0; }
		template <class T> SInt32 GetNthEffectDuration(T* m, SInt32 n) { auto* e = NthEffect(m, n); return e ? static_cast<SInt32>(e->duration) : 0; }
		template <class T> EffectSettingF* GetNthEffectMagicEffect(T* m, SInt32 n) { auto* e = NthEffect(m, n); return e ? static_cast<EffectSettingF*>(e->mgef) : nullptr; }

		template <class T>
		void RegisterMagic(VMClassRegistry* r, const char* a_class)
		{
			Register(r, a_class, "GetNumEffects", &GetNumEffects<T>);
			Register(r, a_class, "GetNthEffectMagnitude", &GetNthEffectMagnitude<T>);
			Register(r, a_class, "SetNthEffectMagnitude", &SetNthEffectMagnitude<T>);
			Register(r, a_class, "GetNthEffectArea", &GetNthEffectArea<T>);
			Register(r, a_class, "GetNthEffectDuration", &GetNthEffectDuration<T>);
			Register(r, a_class, "GetNthEffectMagicEffect", &GetNthEffectMagicEffect<T>);
		}

		// ================= Utility(配列を作る、大きさを変える)=================
		template <class T> std::vector<T> CreateArray(StaticFunctionTag*, SInt32 a_size, T a_fill) { return a_size > 0 ? std::vector<T>(static_cast<std::size_t>(a_size), a_fill) : std::vector<T>{}; }
		template <class T> std::vector<T> ResizeArray(StaticFunctionTag*, std::vector<T> a_in, SInt32 a_size, T a_fill)
		{
			if (a_size <= 0) return {};
			a_in.resize(static_cast<std::size_t>(a_size), a_fill);
			return a_in;
		}

		// ================= イベントの登録(Form、Alias、ActiveMagicEffect で同じ関数を登録する)=================
		template <class T> events::Handle H(T* a_self)
		{
			if constexpr (std::is_same_v<T, TESForm>) return events::HandleOf(a_self);
			else return events::HandleOf(a_self, T::kTypeID);
		}
		template <class T> void RegisterForKey(T* s, SInt32 k) { events::RegisterKey(H(s), k); }
		template <class T> void UnregisterForKey(T* s, SInt32 k) { events::UnregisterKey(H(s), k); }
		template <class T> void UnregisterForAllKeys(T* s) { events::UnregisterAllKeys(H(s)); }
		template <class T> void RegisterForMenu(T* s, std::string m) { events::RegisterMenu(H(s), m); }
		template <class T> void UnregisterForMenu(T* s, std::string m) { events::UnregisterMenu(H(s), m); }
		template <class T> void UnregisterForAllMenus(T* s) { events::UnregisterAllMenus(H(s)); }
		template <class T> void RegisterForModEvent(T* s, std::string e, std::string c) { events::RegisterModEvent(H(s), e, c); }
		template <class T> void UnregisterForModEvent(T* s, std::string e) { events::UnregisterModEvent(H(s), e); }
		template <class T> void UnregisterForAllModEvents(T* s) { events::UnregisterAllModEvents(H(s)); }
		// 送信元: Alias はそのクエスト、ActiveMagicEffect は None(SKSE と同じ)。
		template <class T> void SendModEvent(T* a_self, std::string e, std::string s, float n)
		{
			if constexpr (std::is_same_v<T, AliasObj>) events::SendModEvent(a_self->owner, e, s, n);
			else events::SendModEvent(nullptr, e, s, n);
		}
		template <class T> void RegisterForCrosshairRef(T* s) { events::RegisterCrosshairRef(H(s)); }
		template <class T> void UnregisterForCrosshairRef(T* s) { events::UnregisterCrosshairRef(H(s)); }
		template <class T> void RegisterForCameraState(T* s) { events::RegisterCameraState(H(s)); }
		template <class T> void UnregisterForCameraState(T* s) { events::UnregisterCameraState(H(s)); }

		template <class T>
		void RegisterEvents(VMClassRegistry* r, const char* a_class, bool a_withBasic)
		{
			if (a_withBasic) {  // Form は register.cpp で登録ずみ
				Register(r, a_class, "RegisterForKey", &RegisterForKey<T>);
				Register(r, a_class, "UnregisterForKey", &UnregisterForKey<T>);
				Register(r, a_class, "UnregisterForAllKeys", &UnregisterForAllKeys<T>);
				Register(r, a_class, "RegisterForMenu", &RegisterForMenu<T>);
				Register(r, a_class, "UnregisterForMenu", &UnregisterForMenu<T>);
				Register(r, a_class, "UnregisterForAllMenus", &UnregisterForAllMenus<T>);
				Register(r, a_class, "RegisterForModEvent", &RegisterForModEvent<T>);
				Register(r, a_class, "UnregisterForModEvent", &UnregisterForModEvent<T>);
				Register(r, a_class, "UnregisterForAllModEvents", &UnregisterForAllModEvents<T>);
				Register(r, a_class, "SendModEvent", &SendModEvent<T>);
			}
			Register(r, a_class, "RegisterForCrosshairRef", &RegisterForCrosshairRef<T>);
			Register(r, a_class, "UnregisterForCrosshairRef", &UnregisterForCrosshairRef<T>);
			Register(r, a_class, "RegisterForCameraState", &RegisterForCameraState<T>);
			Register(r, a_class, "UnregisterForCameraState", &UnregisterForCameraState<T>);
		}

		// ---- 自己確認(データの読み込みのあと)----
		// 種族のエディター ID の位置を、NordRace(0x00013746)で探す(SKSE のヘッダーの並びが正しくない場合に備える)。
		bool Readable(const void* a_p)
		{
			MEMORY_BASIC_INFORMATION mbi{};
			if (!a_p || !VirtualQuery(a_p, &mbi, sizeof(mbi))) return false;
			return mbi.State == MEM_COMMIT && (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE)) && !(mbi.Protect & PAGE_GUARD);
		}
		void FindRaceEditorIdOffset()
		{
			auto* nord = LookupFormByID(0x00013746);
			if (!nord || nord->formType != 0x0E) { if (g_log) g_log("SKSE_API_CHECK race editorId: NordRace not found"); return; }
			for (std::uintptr_t off = 0x14; off < 0x29C; off += 4) {
				const char* s = At<const char*>(nord, off);
				if (Readable(s) && std::strncmp(s, "NordRace", 9) == 0) {
					if (g_log) g_log("SKSE_API_CHECK race editorId offset=%03X%s", static_cast<unsigned>(off), off == g_raceEditorIdOffset ? "" : " (differs from the default 0x1D0)");
					g_raceEditorIdOffset = off;
					return;
				}
			}
			if (g_log) g_log("SKSE_API_CHECK race editorId: not found in NordRace (GetRace returns None)");
			g_raceEditorIdOffset = 0;
		}

		void OnMessage(std::uint32_t a_type, void*)
		{
			if (a_type != 8) return;  // kMessage_DataLoaded
			FindRaceEditorIdOffset();
			SelfCheck();
		}
	}

	void RegisterSkse(VMClassRegistry* r)
	{
		Register(r, "SKSE", "GetPluginVersion", GetPluginVersion);

		Register(r, "Game", "GetModCount", GetModCount);
		Register(r, "Game", "GetModByName", GetModByName);
		Register(r, "Game", "GetModName", GetModName);
		Register(r, "Game", "GetCameraState", GetCameraState);
		Register(r, "Camera", "GetCameraState", GetCameraState);  // 自作の Game.pex は Camera.GetCameraState を呼ぶ(SE と共通の宣言)
		Register(r, "Game", "GetCurrentCrosshairRef", GetCurrentCrosshairRef);
		Register(r, "Game", "UpdateHairColor", UpdateHairColor);

		Register(r, "Quest", "GetQuest", GetQuest);
		Register(r, "Quest", "GetID", QuestGetID);
		Register(r, "Quest", "GetNumAliases", GetNumAliases);
		Register(r, "Quest", "GetNthAlias", GetNthAlias);
		Register(r, "Quest", "GetAliasByName", GetAliasByName);
		Register(r, "Quest", "GetAliases", GetAliases);
		Register(r, "Alias", "GetName", AliasGetName);
		Register(r, "Alias", "GetId", AliasGetId);

		Register(r, "Race", "GetRace", GetRace);
		Register(r, "Race", "IsRaceFlagSet", IsRaceFlagSet);
		Register(r, "Race", "GetSpellCount", RaceGetSpellCount);
		Register(r, "Race", "GetNthSpell", RaceGetNthSpell);

		Register(r, "Actor", "GetSpellCount", ActorGetSpellCount);
		Register(r, "Actor", "GetNthSpell", ActorGetNthSpell);
		Register(r, "Actor", "IsSwimming", IsSwimming);
		Register(r, "Actor", "QueueNiNodeUpdate", QueueNiNodeUpdate);
		Register(r, "Actor", "ResetExpressionOverrides", ResetExpressionOverrides);
		Register(r, "Actor", "SheatheWeapon", SheatheWeapon);
		Register(r, "Actor", "SetExpressionPhoneme", SetExpressionPhoneme);
		Register(r, "Actor", "SetExpressionModifier", SetExpressionModifier);
		Register(r, "Actor", "GetFurnitureReference", GetFurnitureReference);

		Register(r, "ActorBase", "GetFacePreset", GetFacePreset);
		Register(r, "ActorBase", "SetFacePreset", SetFacePreset);
		Register(r, "ActorBase", "GetHairColor", GetHairColor);
		Register(r, "ActorBase", "SetHairColor", SetHairColor);
		Register(r, "ActorBase", "GetHeight", GetHeight);
		Register(r, "ActorBase", "GetSpellCount", NPCGetSpellCount);
		Register(r, "ActorBase", "GetNthSpell", NPCGetNthSpell);
		Register(r, "ActorBase", "GetVoiceType", GetVoiceType);

		Register(r, "ActiveMagicEffect", "GetTimeElapsed", GetTimeElapsed);
		Register(r, "ActiveMagicEffect", "GetDuration", GetDuration);
		Register(r, "ActiveMagicEffect", "GetMagnitude", GetMagnitude);

		Register(r, "Armor", "AddSlotToMask", ArmorAddSlot);
		Register(r, "Armor", "RemoveSlotFromMask", ArmorRemoveSlot);
		Register(r, "Armor", "GetMaskForSlot", GetMaskForSlot);
		Register(r, "ArmorAddon", "GetSlotMask", AddonGetSlotMask);
		Register(r, "ArmorAddon", "SetSlotMask", AddonSetSlotMask);
		Register(r, "ArmorAddon", "AddSlotToMask", AddonAddSlot);
		Register(r, "ArmorAddon", "RemoveSlotFromMask", AddonRemoveSlot);
		Register(r, "Ammo", "IsBolt", IsBolt);
		Register(r, "ColorForm", "GetColor", GetColor);
		Register(r, "ColorForm", "SetColor", SetColor);

		Register(r, "FormList", "AddForms", AddForms);
		Register(r, "FormList", "ToArray", ToArray);
		Register(r, "GameData", "GetAllAmmo", GetAllAmmo);

		Register(r, "Input", "IsKeyPressed", IsKeyPressed);
		Register(r, "Input", "GetNumKeysPressed", GetNumKeysPressed);
		Register(r, "Input", "GetNthKeyPressed", GetNthKeyPressed);
		Register(r, "Math", "Log", Log);
		Register(r, "StringUtil", "Find", Find);
		Register(r, "StringUtil", "GetNthChar", GetNthChar);
		Register(r, "StringUtil", "Split", Split);

		Register(r, "ModEvent", "Create", ModEventCreate);
		Register(r, "ModEvent", "Send", ModEventSend);
		Register(r, "ModEvent", "Release", ModEventRelease);
		Register(r, "ModEvent", "PushInt", PushInt);
		Register(r, "ModEvent", "PushFloat", PushFloat);
		Register(r, "ModEvent", "PushBool", PushBool);
		Register(r, "ModEvent", "PushString", PushString);
		Register(r, "ModEvent", "PushForm", PushForm);

		Register(r, "NetImmerse", "HasNode", HasNode);
		Register(r, "NetImmerse", "GetNodeScale", GetNodeScale);
		Register(r, "NetImmerse", "SetNodeScale", SetNodeScale);

		Register(r, "ObjectReference", "GetNumItems", GetNumItems);
		Register(r, "ObjectReference", "GetNthForm", GetNthForm);
		Register(r, "ObjectReference", "GetContainerForms", GetContainerForms);
		Register(r, "ObjectReference", "GetDisplayName", GetDisplayName);

		Register(r, "Weapon", "GetSkill", WeaponGetSkill);
		Register(r, "Weapon", "SetSkill", WeaponSetSkill);
		Register(r, "Weapon", "GetEquipType", WeaponGetEquipType);
		Register(r, "Scroll", "GetEquipType", ScrollGetEquipType);
		Register(r, "Book", "GetSkill", BookGetSkill);
		Register(r, "HeadPart", "GetType", HeadPartGetType);
		Register(r, "Keyword", "GetString", KeywordGetString);
		Register(r, "Keyword", "GetKeyword", GetKeyword);
		Register(r, "MagicEffect", "GetSkillLevel", GetSkillLevel);

		RegisterMagic<SpellF>(r, "Spell");
		RegisterMagic<EnchantmentF>(r, "Enchantment");
		RegisterMagic<IngredientF>(r, "Ingredient");
		RegisterMagic<PotionF>(r, "Potion");
		RegisterMagic<ScrollF>(r, "Scroll");

		Register(r, "Utility", "CreateIntArray", &CreateArray<SInt32>);
		Register(r, "Utility", "CreateFloatArray", &CreateArray<float>);
		Register(r, "Utility", "CreateBoolArray", &CreateArray<bool>);
		Register(r, "Utility", "CreateStringArray", &CreateArray<std::string>);
		Register(r, "Utility", "CreateFormArray", &CreateArray<TESForm*>);
		Register(r, "Utility", "CreateAliasArray", &CreateArray<AliasObj*>);
		Register(r, "Utility", "ResizeIntArray", &ResizeArray<SInt32>);
		Register(r, "Utility", "ResizeFloatArray", &ResizeArray<float>);
		Register(r, "Utility", "ResizeBoolArray", &ResizeArray<bool>);
		Register(r, "Utility", "ResizeStringArray", &ResizeArray<std::string>);
		Register(r, "Utility", "ResizeFormArray", &ResizeArray<TESForm*>);
		Register(r, "Utility", "ResizeAliasArray", &ResizeArray<AliasObj*>);

		RegisterEvents<TESForm>(r, "Form", false);
		RegisterEvents<AliasObj>(r, "Alias", true);
		RegisterEvents<EffectObj>(r, "ActiveMagicEffect", true);
	}

	void InstallSkse(void (*a_log)(const char*, ...))
	{
		g_log = a_log;
		plugins::AddInternalListener(&OnMessage);
	}

	// データの読み込みのあと、フォームの配置を読む関数をバニラのフォームで試し、結果をログに書く(SKSE_API_CHECK)。
	// 値は Skyrim.esm のもの(CK で確かめられる)。PASS でないものは、配置が想定と違う疑いがある。
	void SelfCheck()
	{
		if (!g_log) return;
		int pass = 0, fail = 0;
		auto check = [&](const char* a_what, bool a_ok, const std::string& a_detail) {
			(a_ok ? pass : fail)++;
			g_log("SKSE_API_CHECK %s %s %s", a_ok ? "PASS" : "FAIL", a_what, a_detail.c_str());
		};
		auto hex = [](UInt32 v) { char b[16]; std::snprintf(b, sizeof(b), "%08X", v); return std::string(b); };

		check("Game.GetModName(0)", IEquals(LoadedModName(0), "Skyrim.esm"), LoadedModName(0) ? LoadedModName(0) : "(null)");
		check("Game.GetModByName(Skyrim.esm)", ModIndexOf("Skyrim.esm") == 0, std::to_string(ModIndexOf("Skyrim.esm")) + " of " + std::to_string(LoadedModCount()));
		auto* race = GetRace(nullptr, "nordrace");
		check("Race.GetRace(nordrace)", race && race->formID == 0x00013746, race ? hex(race->formID) : "None");
		if (race) check("Race.GetSpellCount(NordRace)", RaceGetSpellCount(race) > 0, std::to_string(RaceGetSpellCount(race)));
		auto* quest = GetQuest(nullptr, "MQ101");
		check("Quest.GetQuest(MQ101)", quest && quest->formID == 0x0003372B, quest ? hex(quest->formID) : "None");
		if (quest) {
			auto* alias = GetNthAlias(quest, 0);
			check("Quest.GetNthAlias(MQ101, 0)", alias && alias->name.data && GetAliasByName(quest, alias->name.data) == alias,
				std::to_string(GetNumAliases(quest)) + " aliases, first=" + (alias && alias->name.data ? alias->name.data : "(null)") + " id=" + (alias ? std::to_string(alias->aliasId) : "-"));
		}
		auto* keyword = GetKeyword(nullptr, "ArmorCuirass");
		check("Keyword.GetKeyword(ArmorCuirass)", keyword && keyword->formID == 0x0006C0EC, keyword ? hex(keyword->formID) : "None");
		if (auto* cuirass = static_cast<ArmorF*>(LookupFormByID(0x00012E49)); cuirass && cuirass->formType == 0x1A) {  // ArmorIronCuirass
			const SInt32 before = static_cast<SInt32>(Armor::Parts(cuirass));
			const SInt32 added = ArmorAddSlot(cuirass, GetMaskForSlot(nullptr, 52));
			const SInt32 removed = ArmorRemoveSlot(cuirass, GetMaskForSlot(nullptr, 52));
			check("Armor.AddSlotToMask/RemoveSlotFromMask", before == 4 && added == (4 | (1 << 22)) && removed == 4, std::to_string(before) + " -> " + std::to_string(added) + " -> " + std::to_string(removed));
			check("Form.HasKeyword(ArmorIronCuirass, ArmorCuirass)", keyword && HasKeyword(cuirass, keyword), "");
		}
		if (auto* sword = static_cast<WeaponF*>(LookupFormByID(0x00012EB7)); sword && sword->formType == 0x29)  // IronSword
			check("Weapon.GetSkill(IronSword)", WeaponGetSkill(sword) == "OneHanded", WeaponGetSkill(sword));
		if (auto* flames = static_cast<SpellF*>(LookupFormByID(0x00012FCD)); flames && flames->formType == 0x16) {  // Flames
			auto* mgef = GetNthEffectMagicEffect(flames, 0);
			check("Spell.GetNumEffects(Flames)", GetNumEffects(flames) >= 1 && mgef && mgef->formType == 0x12, std::to_string(GetNumEffects(flames)) + " first=" + (mgef ? hex(mgef->formID) : "None"));
		}
		if (auto* arrow = static_cast<AmmoF*>(LookupFormByID(0x0001397D)); arrow && arrow->formType == 0x2A)  // IronArrow
			check("Ammo.IsBolt(IronArrow)", !IsBolt(arrow), IsBolt(arrow) ? "true" : "false");
		if (auto* player = static_cast<NPCF*>(LookupFormByID(0x00000007)); player && player->formType == 0x2B)
			check("ActorBase.GetHeight(Player)", GetHeight(player) > 0.5f && GetHeight(player) < 2.0f, std::to_string(GetHeight(player)));
		g_log("SKSE_API_CHECK done pass=%d fail=%d", pass, fail);
	}
}
