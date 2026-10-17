// SexLab(1.63 SE beta 8 など)が使う、SKSE 追加のネイティブ関数。
// 宣言(名前、引数、戻り値)と動作は SKSE64 2.0.17 の Papyrus のスクリプト(.psc)と同じにした。コードは写していない。
//
// 二つに分けて登録する:
//  - どの版でも登録するもの: ゲームの構造体を読まないもの(文字列、配列、ModEvent、イベントの登録、プラグインの版)。
//  - 1.5.97 だけで登録するもの: ゲームの構造体(クエスト、魔法効果、アクター、データの一覧、カメラなど)を読むもの。
//    CommonLib(MIT 版)の配置は 1.5.97 のもので、1.7.104 では確かめていない(Engine Fixes の HoldBackUnverified と同じ考え方)。
//
// SKSE が「待たずに実行」(NoWait)にしている関数は、ここでも RegisterFunction の最後の引数を true にする。
// そうしないと、呼び出しのたびにメインスレッドの番(1 フレーム)を待つので、SexLab の繰り返しの処理が非常に遅くなる。
#include "../engine.h"
#include "../events/events.h"
#include "../mainthread.h"
#include "../plugins/plugin_host.h"

#include "RE/Skyrim.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace skyshim::papyrus
{
	namespace
	{
		std::string S(const RE::BSFixedString& a_s) { return a_s.data() ? std::string(a_s.c_str()) : std::string(); }

		std::string Upper(std::string a_s)
		{
			std::transform(a_s.begin(), a_s.end(), a_s.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
			return a_s;
		}

		// ---- StringUtil(1 バイト単位。SKSE と同じ) ----

		std::string StrGetNthChar(RE::StaticFunctionTag*, RE::BSFixedString a_str, std::int32_t a_index)
		{
			const std::string s = S(a_str);
			return (a_index < 0 || static_cast<std::size_t>(a_index) >= s.size()) ? std::string() : std::string(1, s[a_index]);
		}

		unsigned char FirstChar(const RE::BSFixedString& a_c) { return a_c.data() ? static_cast<unsigned char>(a_c.c_str()[0]) : 0; }
		bool StrIsLetter(RE::StaticFunctionTag*, RE::BSFixedString a_c) { return std::isalpha(FirstChar(a_c)) != 0; }
		bool StrIsDigit(RE::StaticFunctionTag*, RE::BSFixedString a_c) { return std::isdigit(FirstChar(a_c)) != 0; }
		bool StrIsPunctuation(RE::StaticFunctionTag*, RE::BSFixedString a_c) { return std::ispunct(FirstChar(a_c)) != 0; }
		bool StrIsPrintable(RE::StaticFunctionTag*, RE::BSFixedString a_c) { return std::isprint(FirstChar(a_c)) != 0; }
		std::int32_t StrAsOrd(RE::StaticFunctionTag*, RE::BSFixedString a_c) { return FirstChar(a_c); }
		std::string StrAsChar(RE::StaticFunctionTag*, std::int32_t a_c) { return (a_c <= 0 || a_c > 255) ? std::string() : std::string(1, static_cast<char>(a_c)); }

		// 大文字と小文字を区別せずに探す(SKSE と同じ)。見つからなければ -1。
		std::int32_t StrFind(RE::StaticFunctionTag*, RE::BSFixedString a_str, RE::BSFixedString a_toFind, std::int32_t a_start)
		{
			const std::string s = Upper(S(a_str));
			if (a_start < 0) a_start = 0;
			if (static_cast<std::size_t>(a_start) >= s.size()) return -1;
			const auto pos = s.find(Upper(S(a_toFind)), static_cast<std::size_t>(a_start));
			return pos == std::string::npos ? -1 : static_cast<std::int32_t>(pos);
		}

		// 区切りの文字(a_delim のどれか 1 文字。大文字と小文字は区別しない)で分ける。空の要素は作らない(SKSE と同じ)。
		std::vector<std::string> StrSplit(RE::StaticFunctionTag*, RE::BSFixedString a_str, RE::BSFixedString a_delim)
		{
			const std::string original = S(a_str);
			const std::string s = Upper(original), delims = Upper(S(a_delim));
			std::vector<std::string> out;
			auto start = s.find_first_not_of(delims);
			while (start != std::string::npos) {
				const auto end = s.find_first_of(delims, start);
				out.push_back(original.substr(start, end == std::string::npos ? std::string::npos : end - start));
				if (end == std::string::npos) break;
				start = s.find_first_not_of(delims, end);
			}
			return out;
		}

		// ---- Utility: 配列の作成と大きさの変更 ----

		template <class T>
		std::vector<T> CreateArray(RE::StaticFunctionTag*, std::int32_t a_size, T a_fill)
		{
			return a_size > 0 ? std::vector<T>(static_cast<std::size_t>(a_size), a_fill) : std::vector<T>{};
		}

		template <class T>
		std::vector<T> ResizeArray(RE::StaticFunctionTag*, std::vector<T> a_source, std::int32_t a_size, T a_fill)
		{
			if (a_size <= 0) return {};
			a_source.resize(static_cast<std::size_t>(a_size), a_fill);
			return a_source;
		}

		// Utility.GetINIBool / GetINIString(GetINIInt / GetINIFloat は register.cpp)。
		RE::Setting* FindINI(const RE::BSFixedString& a_key)
		{
			if (!a_key.data()) return nullptr;
			if (auto* ini = RE::INISettingCollection::GetSingleton())
				if (auto* s = ini->GetSetting(a_key.c_str())) return s;
			if (auto* prefs = RE::INIPrefSettingCollection::GetSingleton())
				return prefs->GetSetting(a_key.c_str());
			return nullptr;
		}
		bool GetINIBool(RE::StaticFunctionTag*, RE::BSFixedString a_key)
		{
			auto* s = FindINI(a_key);
			if (!s) return false;
			switch (s->GetType()) {
			case RE::Setting::Type::kBool: return s->GetBool();
			case RE::Setting::Type::kFloat: return s->GetFloat() != 0.0f;
			case RE::Setting::Type::kSignedInteger: return s->GetSInt() != 0;
			case RE::Setting::Type::kUnsignedInteger: return s->GetUInt() != 0;
			default: return false;
			}
		}
		std::string GetINIString(RE::StaticFunctionTag*, RE::BSFixedString a_key)
		{
			auto* s = FindINI(a_key);
			return (s && s->GetType() == RE::Setting::Type::kString && s->GetString()) ? std::string(s->GetString()) : std::string();
		}

		// ---- ModEvent(Create で番号を返し、Push* で値を積み、Send で送る) ----

		struct PendingEvent
		{
			std::string                     name;
			std::vector<events::ModEventArg> args;
		};
		std::mutex                                      g_eventMutex;
		std::unordered_map<std::int32_t, PendingEvent> g_events;
		std::int32_t                                    g_nextEvent = 1;

		std::int32_t ModEventCreate(RE::StaticFunctionTag*, RE::BSFixedString a_name)
		{
			if (!a_name.data() || !a_name.c_str()[0]) return 0;
			std::lock_guard l(g_eventMutex);
			if (g_nextEvent <= 0) g_nextEvent = 1;  // 一周したとき(0 は「失敗」の意味なので使わない)
			const auto handle = g_nextEvent++;
			g_events[handle] = { S(a_name), {} };
			return handle;
		}

		template <class T>
		void ModEventPush(RE::StaticFunctionTag*, std::int32_t a_handle, T a_value)
		{
			std::lock_guard l(g_eventMutex);
			if (auto it = g_events.find(a_handle); it != g_events.end()) {
				if constexpr (std::is_same_v<T, RE::BSFixedString>) it->second.args.emplace_back(std::in_place_type<std::string>, S(a_value));
				else it->second.args.emplace_back(std::in_place_type<T>, a_value);
			}
		}

		bool ModEventSend(RE::StaticFunctionTag*, std::int32_t a_handle)
		{
			PendingEvent e;
			{
				std::lock_guard l(g_eventMutex);
				auto it = g_events.find(a_handle);
				if (it == g_events.end()) return false;
				e = std::move(it->second);
				g_events.erase(it);
			}
			events::SendCustomModEvent(e.name, e.args);
			return true;
		}

		void ModEventRelease(RE::StaticFunctionTag*, std::int32_t a_handle)
		{
			std::lock_guard l(g_eventMutex);
			g_events.erase(a_handle);
		}

		// ---- SKSE.GetPluginVersion: 読み込んだ SKSE プラグインの版(名前は大文字と小文字を区別しない)。無ければ -1 ----

		std::int32_t GetPluginVersion(RE::StaticFunctionTag*, RE::BSFixedString a_name)
		{
			struct Ctx { std::string name; std::int32_t version; } ctx{ S(a_name), -1 };
			plugins::ForEachLoaded([](const char*, const char* a_plugin, std::uint32_t a_version, void* a_ctx) {
				auto* c = static_cast<Ctx*>(a_ctx);
				if (a_plugin && _stricmp(a_plugin, c->name.c_str()) == 0) c->version = static_cast<std::int32_t>(a_version);
			}, &ctx);
			return ctx.version;
		}

		// ---- Armor.GetMaskForSlot: 部位の番号(30〜61)から、部位のマスクを求める ----

		std::int32_t ArmorGetMaskForSlot(RE::StaticFunctionTag*, std::int32_t a_slot)
		{
			return (a_slot < 30 || a_slot > 61) ? 0 : static_cast<std::int32_t>(1u << (a_slot - 30));
		}

		// ---- イベントの登録(Form / Alias / ActiveMagicEffect)。登録表は events.cpp で共通 ----

		template <class Self>
		struct Reg
		{
			static void RegisterForKey(Self* a_self, std::int32_t a_key) { events::RegisterKey(events::HandleOf(a_self), a_key); }
			static void UnregisterForKey(Self* a_self, std::int32_t a_key) { events::UnregisterKey(events::HandleOf(a_self), a_key); }
			static void UnregisterForAllKeys(Self* a_self) { events::UnregisterAllKeys(events::HandleOf(a_self)); }
			static void RegisterForMenu(Self* a_self, RE::BSFixedString a_menu) { events::RegisterMenu(events::HandleOf(a_self), S(a_menu)); }
			static void UnregisterForMenu(Self* a_self, RE::BSFixedString a_menu) { events::UnregisterMenu(events::HandleOf(a_self), S(a_menu)); }
			static void UnregisterForAllMenus(Self* a_self) { events::UnregisterAllMenus(events::HandleOf(a_self)); }
			static void RegisterForModEvent(Self* a_self, RE::BSFixedString a_event, RE::BSFixedString a_callback) { events::RegisterModEvent(events::HandleOf(a_self), S(a_event), S(a_callback)); }
			static void UnregisterForModEvent(Self* a_self, RE::BSFixedString a_event) { events::UnregisterModEvent(events::HandleOf(a_self), S(a_event)); }
			static void UnregisterForAllModEvents(Self* a_self) { events::UnregisterAllModEvents(events::HandleOf(a_self)); }
			// 送り元のフォームは、Form のスクリプトならそのフォーム。Alias と魔法効果では None(SKSE と同じ)。
			static void SendModEvent(Self* a_self, RE::BSFixedString a_event, RE::BSFixedString a_str, float a_num)
			{
				RE::TESForm* sender = nullptr;
				if constexpr (std::is_same_v<Self, RE::TESForm>) sender = a_self;
				events::SendModEvent(sender, S(a_event), S(a_str), a_num);
			}
			static void RegisterForCrosshairRef(Self* a_self) { events::RegisterCrosshairRef(events::HandleOf(a_self)); }
			static void UnregisterForCrosshairRef(Self* a_self) { events::UnregisterCrosshairRef(events::HandleOf(a_self)); }
		};

		template <class Self>
		void RegisterEvents(RE::BSScript::IVirtualMachine* a_vm, const char* a_class, bool a_withBasics)
		{
			using R = Reg<Self>;
			// Form の RegisterForKey などの基本の 7 個は register.cpp で登録ずみ(a_withBasics が false)。
			if (a_withBasics) {
				a_vm->RegisterFunction("RegisterForKey", a_class, R::RegisterForKey, true);
				a_vm->RegisterFunction("UnregisterForKey", a_class, R::UnregisterForKey, true);
				a_vm->RegisterFunction("RegisterForMenu", a_class, R::RegisterForMenu, true);
				a_vm->RegisterFunction("UnregisterForMenu", a_class, R::UnregisterForMenu, true);
				a_vm->RegisterFunction("RegisterForModEvent", a_class, R::RegisterForModEvent, true);
				a_vm->RegisterFunction("UnregisterForModEvent", a_class, R::UnregisterForModEvent, true);
				a_vm->RegisterFunction("SendModEvent", a_class, R::SendModEvent, true);
			}
			a_vm->RegisterFunction("UnregisterForAllKeys", a_class, R::UnregisterForAllKeys, true);
			a_vm->RegisterFunction("UnregisterForAllMenus", a_class, R::UnregisterForAllMenus, true);
			a_vm->RegisterFunction("UnregisterForAllModEvents", a_class, R::UnregisterForAllModEvents, true);
			a_vm->RegisterFunction("RegisterForCrosshairRef", a_class, R::RegisterForCrosshairRef, true);
			a_vm->RegisterFunction("UnregisterForCrosshairRef", a_class, R::UnregisterForCrosshairRef, true);
		}

#if !defined(SKYRIM_SUPPORT_AE)
		// ================= ここから 1.5.97 だけ(ゲームの構造体を読む) =================

		// ---- Quest ----

		// エディター ID でクエストを探す(大文字と小文字は区別しない)。
		RE::TESQuest* QuestGetQuest(RE::StaticFunctionTag*, RE::BSFixedString a_editorID)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			if (!data || !a_editorID.data()) return nullptr;
			for (auto* form : data->GetFormArray<RE::TESQuest>()) {
				auto* quest = form ? form->As<RE::TESQuest>() : nullptr;
				if (quest && quest->formEditorID.c_str() && _stricmp(quest->formEditorID.c_str(), a_editorID.c_str()) == 0) return quest;
			}
			return nullptr;
		}
		// エディター ID で種族を探す(大文字と小文字は区別しない)。SexLab が、生き物の種族の一覧を作るのに使う。
		RE::TESRace* RaceGetRace(RE::StaticFunctionTag*, RE::BSFixedString a_editorID)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			if (!data || !a_editorID.data()) return nullptr;
			for (auto* form : data->GetFormArray<RE::TESRace>()) {
				auto* race = form ? form->As<RE::TESRace>() : nullptr;
				if (race && race->formEditorID.c_str() && _stricmp(race->formEditorID.c_str(), a_editorID.c_str()) == 0) return race;
			}
			return nullptr;
		}

		std::string QuestGetID(RE::TESQuest* a_self) { return (a_self && a_self->formEditorID.c_str()) ? std::string(a_self->formEditorID.c_str()) : std::string(); }
		std::int32_t QuestGetPriority(RE::TESQuest* a_self) { return a_self ? a_self->data.priority : 0; }
		std::int32_t QuestGetNumAliases(RE::TESQuest* a_self) { return a_self ? static_cast<std::int32_t>(a_self->aliases.size()) : 0; }
		RE::BGSBaseAlias* QuestGetNthAlias(RE::TESQuest* a_self, std::int32_t a_index)
		{
			return (a_self && a_index >= 0 && static_cast<std::uint32_t>(a_index) < a_self->aliases.size()) ? a_self->aliases[a_index] : nullptr;
		}
		RE::BGSBaseAlias* QuestGetAliasByName(RE::TESQuest* a_self, RE::BSFixedString a_name)
		{
			if (!a_self || !a_name.data()) return nullptr;
			for (auto* alias : a_self->aliases)
				if (alias && alias->aliasName.c_str() && _stricmp(alias->aliasName.c_str(), a_name.c_str()) == 0) return alias;
			return nullptr;
		}
		RE::BGSBaseAlias* QuestGetAliasById(RE::TESQuest* a_self, std::int32_t a_id)
		{
			if (!a_self) return nullptr;
			for (auto* alias : a_self->aliases)
				if (alias && alias->aliasID == static_cast<std::uint32_t>(a_id)) return alias;
			return nullptr;
		}
		std::vector<RE::BGSBaseAlias*> QuestGetAliases(RE::TESQuest* a_self)
		{
			std::vector<RE::BGSBaseAlias*> out;
			if (a_self)
				for (auto* alias : a_self->aliases) out.push_back(alias);
			return out;
		}

		// ---- Alias ----

		std::string AliasGetName(RE::BGSBaseAlias* a_self) { return (a_self && a_self->aliasName.c_str()) ? std::string(a_self->aliasName.c_str()) : std::string(); }
		std::int32_t AliasGetID(RE::BGSBaseAlias* a_self) { return a_self ? static_cast<std::int32_t>(a_self->aliasID) : -1; }

		// ---- ActiveMagicEffect ----

		float EffectGetDuration(RE::ActiveEffect* a_self) { return a_self ? a_self->duration : 0.0f; }
		float EffectGetTimeElapsed(RE::ActiveEffect* a_self) { return a_self ? a_self->elapsedSeconds : 0.0f; }
		float EffectGetMagnitude(RE::ActiveEffect* a_self) { return a_self ? a_self->magnitude : 0.0f; }

		// ---- Actor ----

		std::int32_t ActorGetSpellCount(RE::Actor* a_self) { return a_self ? static_cast<std::int32_t>(a_self->addedSpells.size()) : 0; }
		RE::SpellItem* ActorGetNthSpell(RE::Actor* a_self, std::int32_t a_index)
		{
			return (a_self && a_index >= 0 && static_cast<std::uint32_t>(a_index) < a_self->addedSpells.size()) ? a_self->addedSpells[a_index] : nullptr;
		}
		bool ActorIsSwimming(RE::Actor* a_self) { return a_self && a_self->IsSwimming(); }

		// 武器をしまう。ゲームの状態を変えるので、メインスレッドで行う。
		void ActorSheatheWeapon(RE::Actor* a_self)
		{
			if (!a_self) return;
			mainthread::Post([handle = a_self->GetHandle()] {
				if (auto actor = handle.get()) actor->DrawWeaponMagicHands(false);
			});
		}

		// 表情(口の形 = phoneme、目や眉 = modifier)。SKSE と同じく、メインスレッドで値を書き換える。
		enum class FaceKey { kModifier, kPhoneme, kReset };
		void UpdateFace(RE::Actor* a_actor, FaceKey a_key, std::int32_t a_index, float a_value)
		{
			if (!a_actor) return;
			mainthread::Post([handle = a_actor->GetHandle(), a_key, a_index, a_value] {
				auto actor = handle.get();
				auto* anim = actor ? actor->GetFaceGenAnimationData() : nullptr;
				if (!anim) return;
				auto* manager = RE::BSFaceGenManager::GetSingleton();
				RE::BSSpinLockGuard guard(anim->lock);
				if (a_key == FaceKey::kReset) {
					anim->ClearExpressionOverride();
					anim->Reset(1.0f, true, true, false, false);
					if (manager) manager->isReset = 1;
					return;
				}
				auto& keyframe = a_key == FaceKey::kPhoneme ? anim->phenomeKeyFrame : anim->modifierKeyFrame;
				if (a_index < 0 || static_cast<std::uint32_t>(a_index) >= keyframe.count || !keyframe.values) return;
				if (manager) manager->isReset = 0;
				keyframe.SetValue(static_cast<std::uint32_t>(a_index), a_value);
			});
		}
		void ActorSetExpressionPhoneme(RE::Actor* a_self, std::int32_t a_index, float a_value) { UpdateFace(a_self, FaceKey::kPhoneme, a_index, a_value); }
		void ActorSetExpressionModifier(RE::Actor* a_self, std::int32_t a_index, float a_value) { UpdateFace(a_self, FaceKey::kModifier, a_index, a_value); }
		void ActorResetExpressionOverrides(RE::Actor* a_self) { UpdateFace(a_self, FaceKey::kReset, 0, 0.0f); }
		// 座っている家具。SexLab が、ベッドを使っているかの判定に使う。
		RE::TESObjectREFR* ActorGetFurnitureReference(RE::Actor* a_self)
		{
			if (!a_self) return nullptr;
			const auto ref = a_self->GetOccupiedFurniture().get();
			return ref.get();
		}

		// ---- ArmorAddon ----

		std::int32_t ArmorAddonGetSlotMask(RE::TESObjectARMA* a_self) { return a_self ? static_cast<std::int32_t>(a_self->GetSlotMask()) : 0; }

		// ---- 部位のマスクの書き換え(Armor と ArmorAddon で共通。SOS が、防具にスロット 52 を足し引きするのに使う) ----
		// 戻り値は、書き換えたあとのマスク。

		std::int32_t AddSlot(RE::BGSBipedObjectForm* a_form, std::int32_t a_mask)
		{
			return a_form ? static_cast<std::int32_t>(a_form->AddSlotToMask(static_cast<RE::BIPED_MODEL::BipedObjectSlot>(a_mask))) : 0;
		}
		std::int32_t RemoveSlot(RE::BGSBipedObjectForm* a_form, std::int32_t a_mask)
		{
			return a_form ? static_cast<std::int32_t>(a_form->RemoveSlotFromMask(static_cast<RE::BIPED_MODEL::BipedObjectSlot>(a_mask))) : 0;
		}
		std::int32_t ArmorAddSlotToMask(RE::TESObjectARMO* a_self, std::int32_t a_mask) { return AddSlot(a_self, a_mask); }
		std::int32_t ArmorRemoveSlotFromMask(RE::TESObjectARMO* a_self, std::int32_t a_mask) { return RemoveSlot(a_self, a_mask); }
		std::int32_t ArmorAddonAddSlotToMask(RE::TESObjectARMA* a_self, std::int32_t a_mask) { return AddSlot(a_self, a_mask); }
		std::int32_t ArmorAddonRemoveSlotFromMask(RE::TESObjectARMA* a_self, std::int32_t a_mask) { return RemoveSlot(a_self, a_mask); }

		// ---- 3D(SOS が使う) ----

		// アクターの 3D を作り直す(装備や骨の大きさの変更を見た目に反映する)。SKSE と同じく、キャラクター(NPC とプレイヤー)だけが対象で、
		// 体重の更新はしない。SKSE64 2.0.17 の Actor::QueueNiNodeUpdate(0x693110)は、CommonLib の Actor::DoReset3D(ID 39181)と同じ関数。
		void ActorQueueNiNodeUpdate(RE::Actor* a_self)
		{
			if (a_self && a_self->GetFormType() == RE::FormType::ActorCharacter) a_self->DoReset3D(false);
		}

		// エディター ID でキーワードを探す(大文字と小文字は区別しない)。SKSE の Form.HasKeywordString(スクリプトで書かれた関数)が使う。
		RE::BGSKeyword* KeywordGetKeyword(RE::StaticFunctionTag*, RE::BSFixedString a_editorID)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			if (!data || !a_editorID.data()) return nullptr;
			for (auto* form : data->GetFormArray<RE::BGSKeyword>()) {
				auto* keyword = form ? form->As<RE::BGSKeyword>() : nullptr;
				if (keyword && keyword->formEditorID.c_str() && _stricmp(keyword->formEditorID.c_str(), a_editorID.c_str()) == 0) return keyword;
			}
			return nullptr;
		}

		// 参照の 3D(firstPerson が真なら一人称の 3D)の中に、その名前のノードがあるか。3D が読み込まれていなければ偽。
		bool NetImmerseHasNode(RE::StaticFunctionTag*, RE::TESObjectREFR* a_ref, RE::BSFixedString a_node, bool a_firstPerson)
		{
			if (!a_ref || !a_node.data()) return false;
			auto* root = a_ref->Get3D(a_firstPerson);
			return root && root->GetObjectByName(a_node) != nullptr;
		}

		// ---- 呪文や薬などの効果(Spell、Enchantment、Potion、Ingredient、Scroll で共通) ----

		RE::Effect* NthEffect(RE::MagicItem* a_item, std::int32_t a_index)
		{
			return (a_item && a_index >= 0 && static_cast<std::uint32_t>(a_index) < a_item->effects.size()) ? a_item->effects[a_index] : nullptr;
		}

		template <class Item>
		struct Magic
		{
			static std::int32_t GetNumEffects(Item* a_self) { return a_self ? static_cast<std::int32_t>(a_self->effects.size()) : 0; }
			static RE::EffectSetting* GetNthEffectMagicEffect(Item* a_self, std::int32_t a_index) { auto* e = NthEffect(a_self, a_index); return e ? e->baseEffect : nullptr; }
			static float GetNthEffectMagnitude(Item* a_self, std::int32_t a_index) { auto* e = NthEffect(a_self, a_index); return e ? e->effectItem.magnitude : 0.0f; }
			static std::int32_t GetNthEffectArea(Item* a_self, std::int32_t a_index) { auto* e = NthEffect(a_self, a_index); return e ? static_cast<std::int32_t>(e->effectItem.area) : 0; }
			static std::int32_t GetNthEffectDuration(Item* a_self, std::int32_t a_index) { auto* e = NthEffect(a_self, a_index); return e ? static_cast<std::int32_t>(e->effectItem.duration) : 0; }
		};

		template <class Item>
		void RegisterMagic(RE::BSScript::IVirtualMachine* a_vm, const char* a_class)
		{
			using M = Magic<Item>;
			a_vm->RegisterFunction("GetNumEffects", a_class, M::GetNumEffects, true);
			a_vm->RegisterFunction("GetNthEffectMagicEffect", a_class, M::GetNthEffectMagicEffect, true);
			a_vm->RegisterFunction("GetNthEffectMagnitude", a_class, M::GetNthEffectMagnitude, true);
			a_vm->RegisterFunction("GetNthEffectArea", a_class, M::GetNthEffectArea, true);
			a_vm->RegisterFunction("GetNthEffectDuration", a_class, M::GetNthEffectDuration, true);
		}

		// ---- Game: 読み込んだ esp / esm ----

		// 通常のファイルは読み込み順の番号。軽量化したファイル(ESL)は 256 + 軽量の番号。無ければ 255(SKSE と同じ)。
		std::int32_t GameGetModByName(RE::StaticFunctionTag*, RE::BSFixedString a_name)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			if (!data || !a_name.data()) return 0xFF;
			if (auto* file = data->LookupLoadedModByName(a_name.c_str())) return file->GetCompileIndex();
			if (auto* file = data->LookupLoadedLightModByName(a_name.c_str())) return 0x100 + file->GetSmallFileCompileIndex();
			return 0xFF;
		}
		std::int32_t GameGetModCount(RE::StaticFunctionTag*)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			return data ? static_cast<std::int32_t>(data->compiledFileCollection.files.size()) : 0;
		}
		std::int32_t GameGetLightModCount(RE::StaticFunctionTag*)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			return data ? static_cast<std::int32_t>(data->compiledFileCollection.smallFiles.size()) : 0;
		}
		// 番号(GetModByName と同じ数え方)からファイル名を返す。
		std::string GameGetModName(RE::StaticFunctionTag*, std::int32_t a_index)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			if (!data || a_index < 0) return {};
			const auto& c = data->compiledFileCollection;
			if (a_index < 0xFF) {
				for (auto* f : c.files)
					if (f && f->GetCompileIndex() == a_index) return std::string(f->GetFilename());
			} else if (a_index >= 0x100) {
				for (auto* f : c.smallFiles)
					if (f && f->GetSmallFileCompileIndex() == a_index - 0x100) return std::string(f->GetFilename());
			}
			return {};
		}
		std::int32_t GameGetLightModByName(RE::StaticFunctionTag*, RE::BSFixedString a_name)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			const auto* file = (data && a_name.data()) ? data->LookupLoadedLightModByName(a_name.c_str()) : nullptr;
			return file ? file->GetSmallFileCompileIndex() : 0xFFFF;
		}
		std::string GameGetLightModName(RE::StaticFunctionTag* a_tag, std::int32_t a_index) { return a_index < 0 ? std::string() : GameGetModName(a_tag, 0x100 + a_index); }

		// ---- Camera ----

		// カメラの状態の番号(0 = 一人称、8 = 三人称 など)。分からなければ -1。
		std::int32_t CameraGetCameraState(RE::StaticFunctionTag*)
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) return -1;
			return static_cast<std::int32_t>(camera->currentState->id);
		}

		// ---- Input ----

		bool InputIsKeyPressed(RE::StaticFunctionTag*, std::int32_t a_key) { return events::IsKeyPressed(a_key); }
		std::int32_t InputGetNumKeysPressed(RE::StaticFunctionTag*) { return static_cast<std::int32_t>(events::PressedKeys().size()); }
		std::int32_t InputGetNthKeyPressed(RE::StaticFunctionTag*, std::int32_t a_n)
		{
			const auto keys = events::PressedKeys();
			return (a_n >= 0 && static_cast<std::size_t>(a_n) < keys.size()) ? keys[a_n] : -1;
		}

		// ---- ObjectReference ----

		// 入れ物(アクターの持ち物を含む)の中身で、数が 1 以上のもの。元の中身と、後から増減した分をまとめて数える。
		std::vector<RE::TESForm*> ContainerForms(RE::TESObjectREFR* a_ref)
		{
			std::vector<RE::TESForm*> out;
			if (!a_ref) return out;
			for (auto& [object, entry] : a_ref->GetInventory())
				if (object && entry.first > 0) out.push_back(object);
			return out;
		}
		std::vector<RE::TESForm*> RefGetContainerForms(RE::TESObjectREFR* a_self) { return ContainerForms(a_self); }
		std::int32_t RefGetNumItems(RE::TESObjectREFR* a_self) { return static_cast<std::int32_t>(ContainerForms(a_self).size()); }
		RE::TESForm* RefGetNthForm(RE::TESObjectREFR* a_self, std::int32_t a_index)
		{
			const auto forms = ContainerForms(a_self);
			return (a_index >= 0 && static_cast<std::size_t>(a_index) < forms.size()) ? forms[a_index] : nullptr;
		}
		std::string RefGetDisplayName(RE::TESObjectREFR* a_self)
		{
			const char* name = a_self ? a_self->GetDisplayFullName() : nullptr;
			return name ? std::string(name) : std::string();
		}
#endif
	}

	bool RegisterSKSE(RE::BSScript::IVirtualMachine* a_vm)
	{
		if (!a_vm) return false;

		// ArmorAddon は SKSE が加えるスクリプト(Form を継承)。ゲーム本体は、この名前を知らないので、
		// EquipSlot と同じく(equip_api.cpp)、フォームの種類(ARMA)に型の名前を結び付けてから、ID と名前で解決しておく。
		// これが無いと、ArmorAddon を引数に持つスクリプト(NiOverride など)が型を解決できない。
		{
			const auto typeID = static_cast<RE::VMTypeID>(RE::FormType::Armature);
			const bool registered = a_vm->RegisterObjectType(typeID, "ArmorAddon");
			RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> byID, byName;
			const bool gotByID = a_vm->GetScriptObjectType(typeID, byID) && byID;
			const bool gotByName = a_vm->GetScriptObjectType("ArmorAddon", byName) && byName;
			char buf[120];
			std::snprintf(buf, sizeof(buf), "ARMORADDON_TYPE register=%d typeID=%u byID=%d byName=%d", registered ? 1 : 0,
				static_cast<unsigned>(typeID), gotByID ? 1 : 0, gotByName ? 1 : 0);
			engine::LogCall(buf);
		}

		// StringUtil(GetLength と Substring は register.cpp)
		a_vm->RegisterFunction("GetNthChar", "StringUtil", StrGetNthChar, true);
		a_vm->RegisterFunction("IsLetter", "StringUtil", StrIsLetter, true);
		a_vm->RegisterFunction("IsDigit", "StringUtil", StrIsDigit, true);
		a_vm->RegisterFunction("IsPunctuation", "StringUtil", StrIsPunctuation, true);
		a_vm->RegisterFunction("IsPrintable", "StringUtil", StrIsPrintable, true);
		a_vm->RegisterFunction("Find", "StringUtil", StrFind, true);
		a_vm->RegisterFunction("AsOrd", "StringUtil", StrAsOrd, true);
		a_vm->RegisterFunction("AsChar", "StringUtil", StrAsChar, true);
		a_vm->RegisterFunction("Split", "StringUtil", StrSplit, true);

		// Utility
		a_vm->RegisterFunction("GetINIBool", "Utility", GetINIBool, true);
		a_vm->RegisterFunction("GetINIString", "Utility", GetINIString, true);
		a_vm->RegisterFunction("CreateFloatArray", "Utility", CreateArray<float>, true);
		a_vm->RegisterFunction("CreateIntArray", "Utility", CreateArray<std::int32_t>, true);
		a_vm->RegisterFunction("CreateBoolArray", "Utility", CreateArray<bool>, true);
		a_vm->RegisterFunction("CreateStringArray", "Utility", CreateArray<RE::BSFixedString>, true);
		a_vm->RegisterFunction("CreateFormArray", "Utility", CreateArray<RE::TESForm*>, true);
		a_vm->RegisterFunction("CreateAliasArray", "Utility", CreateArray<RE::BGSBaseAlias*>, true);
		a_vm->RegisterFunction("ResizeFloatArray", "Utility", ResizeArray<float>, true);
		a_vm->RegisterFunction("ResizeIntArray", "Utility", ResizeArray<std::int32_t>, true);
		a_vm->RegisterFunction("ResizeBoolArray", "Utility", ResizeArray<bool>, true);
		a_vm->RegisterFunction("ResizeStringArray", "Utility", ResizeArray<RE::BSFixedString>, true);
		a_vm->RegisterFunction("ResizeFormArray", "Utility", ResizeArray<RE::TESForm*>, true);
		a_vm->RegisterFunction("ResizeAliasArray", "Utility", ResizeArray<RE::BGSBaseAlias*>, true);

		// ModEvent
		a_vm->RegisterFunction("Create", "ModEvent", ModEventCreate, true);
		a_vm->RegisterFunction("Send", "ModEvent", ModEventSend, true);
		a_vm->RegisterFunction("Release", "ModEvent", ModEventRelease, true);
		a_vm->RegisterFunction("PushBool", "ModEvent", ModEventPush<bool>, true);
		a_vm->RegisterFunction("PushInt", "ModEvent", ModEventPush<std::int32_t>, true);
		a_vm->RegisterFunction("PushFloat", "ModEvent", ModEventPush<float>, true);
		a_vm->RegisterFunction("PushString", "ModEvent", ModEventPush<RE::BSFixedString>, true);
		a_vm->RegisterFunction("PushForm", "ModEvent", ModEventPush<RE::TESForm*>, true);

		a_vm->RegisterFunction("GetPluginVersion", "SKSE", GetPluginVersion, true);
		a_vm->RegisterFunction("GetMaskForSlot", "Armor", ArmorGetMaskForSlot, true);

		// イベントの登録
		RegisterEvents<RE::TESForm>(a_vm, "Form", false);
		RegisterEvents<RE::BGSBaseAlias>(a_vm, "Alias", true);
		RegisterEvents<RE::ActiveEffect>(a_vm, "ActiveMagicEffect", true);

#if !defined(SKYRIM_SUPPORT_AE)
		a_vm->RegisterFunction("GetQuest", "Quest", QuestGetQuest);
		a_vm->RegisterFunction("GetID", "Quest", QuestGetID);
		a_vm->RegisterFunction("GetPriority", "Quest", QuestGetPriority);
		a_vm->RegisterFunction("GetNumAliases", "Quest", QuestGetNumAliases);
		a_vm->RegisterFunction("GetNthAlias", "Quest", QuestGetNthAlias);
		a_vm->RegisterFunction("GetAliasByName", "Quest", QuestGetAliasByName);
		a_vm->RegisterFunction("GetAliasById", "Quest", QuestGetAliasById);
		a_vm->RegisterFunction("GetAliases", "Quest", QuestGetAliases);

		a_vm->RegisterFunction("GetRace", "Race", RaceGetRace);

		a_vm->RegisterFunction("GetName", "Alias", AliasGetName);
		a_vm->RegisterFunction("GetID", "Alias", AliasGetID);

		a_vm->RegisterFunction("GetDuration", "ActiveMagicEffect", EffectGetDuration);
		a_vm->RegisterFunction("GetTimeElapsed", "ActiveMagicEffect", EffectGetTimeElapsed);
		a_vm->RegisterFunction("GetMagnitude", "ActiveMagicEffect", EffectGetMagnitude);

		a_vm->RegisterFunction("GetSpellCount", "Actor", ActorGetSpellCount);
		a_vm->RegisterFunction("GetNthSpell", "Actor", ActorGetNthSpell);
		a_vm->RegisterFunction("IsSwimming", "Actor", ActorIsSwimming);
		a_vm->RegisterFunction("SheatheWeapon", "Actor", ActorSheatheWeapon);
		a_vm->RegisterFunction("SetExpressionPhoneme", "Actor", ActorSetExpressionPhoneme);
		a_vm->RegisterFunction("SetExpressionModifier", "Actor", ActorSetExpressionModifier);
		a_vm->RegisterFunction("ResetExpressionOverrides", "Actor", ActorResetExpressionOverrides);
		a_vm->RegisterFunction("GetFurnitureReference", "Actor", ActorGetFurnitureReference);

		a_vm->RegisterFunction("GetSlotMask", "ArmorAddon", ArmorAddonGetSlotMask);
		a_vm->RegisterFunction("AddSlotToMask", "Armor", ArmorAddSlotToMask);
		a_vm->RegisterFunction("RemoveSlotFromMask", "Armor", ArmorRemoveSlotFromMask);
		a_vm->RegisterFunction("AddSlotToMask", "ArmorAddon", ArmorAddonAddSlotToMask);
		a_vm->RegisterFunction("RemoveSlotFromMask", "ArmorAddon", ArmorAddonRemoveSlotFromMask);

		a_vm->RegisterFunction("QueueNiNodeUpdate", "Actor", ActorQueueNiNodeUpdate);
		a_vm->RegisterFunction("HasNode", "NetImmerse", NetImmerseHasNode);
		a_vm->RegisterFunction("GetKeyword", "Keyword", KeywordGetKeyword, true);

		RegisterMagic<RE::SpellItem>(a_vm, "Spell");
		RegisterMagic<RE::EnchantmentItem>(a_vm, "Enchantment");
		RegisterMagic<RE::AlchemyItem>(a_vm, "Potion");
		RegisterMagic<RE::IngredientItem>(a_vm, "Ingredient");
		RegisterMagic<RE::ScrollItem>(a_vm, "Scroll");

		a_vm->RegisterFunction("GetModByName", "Game", GameGetModByName, true);
		a_vm->RegisterFunction("GetModCount", "Game", GameGetModCount, true);
		a_vm->RegisterFunction("GetModName", "Game", GameGetModName, true);
		a_vm->RegisterFunction("GetLightModCount", "Game", GameGetLightModCount, true);
		a_vm->RegisterFunction("GetLightModByName", "Game", GameGetLightModByName, true);
		a_vm->RegisterFunction("GetLightModName", "Game", GameGetLightModName, true);

		a_vm->RegisterFunction("GetCameraState", "Camera", CameraGetCameraState, true);

		a_vm->RegisterFunction("IsKeyPressed", "Input", InputIsKeyPressed, true);
		a_vm->RegisterFunction("GetNumKeysPressed", "Input", InputGetNumKeysPressed, true);
		a_vm->RegisterFunction("GetNthKeyPressed", "Input", InputGetNthKeyPressed, true);

		a_vm->RegisterFunction("GetContainerForms", "ObjectReference", RefGetContainerForms);
		a_vm->RegisterFunction("GetNumItems", "ObjectReference", RefGetNumItems);
		a_vm->RegisterFunction("GetNthForm", "ObjectReference", RefGetNthForm);
		a_vm->RegisterFunction("GetDisplayName", "ObjectReference", RefGetDisplayName);
		engine::LogCall("SKSE_API registered (1.5.97: all)");
#else
		engine::LogCall("SKSE_API registered (1.7.104: strings, arrays, ModEvent and event registration only; functions that read game structures are held back)");
#endif
		return true;
	}
}
