// Enhanced Character Edit と AddItemMenuSE が使う、SKSE 追加のネイティブ関数(フォームの読み書き)。
// 宣言(名前、引数、戻り値)と動作は SKSE64 2.0.17 の Papyrus のスクリプト(.psc)に合わせた。コードは写していない。
//
// ゲームの構造体(ActorBase の顔のデータ、色のフォーム)を読み書きするものは、skse_api.cpp と同じく 1.5.97 だけで登録する。
// 「待たずに実行」(NoWait)にしないもの(3D や名前を書き換えるもの)は、ゲームのメインスレッドで実行される。
#include "../engine.h"

#include "RE/Skyrim.h"

#include <cstring>

namespace skyshim::papyrus
{
	namespace
	{
		// ---- Game ----
		// フォーム ID からフォームを探す。Game.GetForm と違い、0x80000000 以上(実行中に作られたフォーム)も探す。
		RE::TESForm* GameGetFormEx(RE::StaticFunctionTag*, std::int32_t a_formID)
		{
			return a_formID != 0 ? RE::TESForm::LookupByID(static_cast<RE::FormID>(a_formID)) : nullptr;
		}

#if !defined(SKYRIM_SUPPORT_AE)
		// ---- ActorBase:顔のプリセット(0 = 鼻、1 = 不明、2 = 口、3 = 目)と髪の色 ----
		std::int32_t NpcGetFacePreset(RE::TESNPC* a_self, std::int32_t a_index)
		{
			if (!a_self || a_index < 0 || a_index >= RE::TESNPC::FaceData::Parts::kTotal || !a_self->faceData) return -1;
			return a_self->faceData->parts[a_index];
		}

		void NpcSetFacePreset(RE::TESNPC* a_self, std::int32_t a_value, std::int32_t a_index)
		{
			if (!a_self || a_index < 0 || a_index >= RE::TESNPC::FaceData::Parts::kTotal) return;
			if (!a_self->faceData) {
				// 顔のデータを持たない NPC には、全部 0 のデータを作る(ゲームのヒープに取る。NPC の破棄でゲームが解放する)。
				auto* data = static_cast<RE::TESNPC::FaceData*>(RE::malloc(sizeof(RE::TESNPC::FaceData)));
				if (!data) return;
				std::memset(data, 0, sizeof(RE::TESNPC::FaceData));
				a_self->faceData = data;
			}
			a_self->faceData->parts[a_index] = a_value;
		}

		RE::BGSColorForm* NpcGetHairColor(RE::TESNPC* a_self)
		{
			return (a_self && a_self->headRelatedData) ? a_self->headRelatedData->hairColor : nullptr;
		}

		void NpcSetHairColor(RE::TESNPC* a_self, RE::BGSColorForm* a_color)
		{
			if (a_self) a_self->SetHairColor(a_color);
		}

		// ---- ColorForm:色は 0xAARRGGBB の整数(ColorComponent.GetRed などと同じ並び) ----
		std::int32_t ColorGetColor(RE::BGSColorForm* a_self)
		{
			if (!a_self) return 0;
			const auto& c = a_self->color;
			return static_cast<std::int32_t>((static_cast<std::uint32_t>(c.alpha) << 24) | (static_cast<std::uint32_t>(c.red) << 16) |
											 (static_cast<std::uint32_t>(c.green) << 8) | static_cast<std::uint32_t>(c.blue));
		}

		void ColorSetColor(RE::BGSColorForm* a_self, std::int32_t a_color)
		{
			if (!a_self) return;
			const auto v = static_cast<std::uint32_t>(a_color);
			a_self->color.alpha = static_cast<std::uint8_t>(v >> 24);
			a_self->color.red = static_cast<std::uint8_t>(v >> 16);
			a_self->color.green = static_cast<std::uint8_t>(v >> 8);
			a_self->color.blue = static_cast<std::uint8_t>(v);
		}

		// プレイヤーの髪の色を、ActorBase の髪の色から、表示中の 3D(三人称と一人称)に反映する。
		// 色の値は 128 で割る(ゲームの髪の色の扱いと同じ。CommonLib の Actor::UpdateHairColor も同じ)。
		void GameUpdateHairColor(RE::StaticFunctionTag*)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* npc = player ? player->GetActorBase() : nullptr;
			auto* hair = npc ? NpcGetHairColor(npc) : nullptr;
			if (!hair) return;
			RE::NiColor color;
			color.red = static_cast<float>(hair->color.red) / 128.0f;
			color.green = static_cast<float>(hair->color.green) / 128.0f;
			color.blue = static_cast<float>(hair->color.blue) / 128.0f;
			for (const bool firstPerson : { false, true })
				if (auto* root = player->Get3D(firstPerson)) root->UpdateHairColor(color);
		}

		// ---- 名前 ----
		// フォームの名前(FULL)を変える。名前を持たない種類のフォームでは何もしない。
		void FormSetName(RE::TESForm* a_self, RE::BSFixedString a_name)
		{
			auto* full = a_self ? a_self->As<RE::TESFullName>() : nullptr;
			if (full) full->SetFullName(a_name.data() ? a_name.c_str() : "");
		}

		// 参照の表示名を変える。クエストのエイリアスが名前を使っているときは、force が真のときだけ置き換える。
		bool RefSetDisplayName(RE::TESObjectREFR* a_self, RE::BSFixedString a_name, bool a_force)
		{
			return a_self && a_self->SetDisplayName(a_name, a_force);
		}
#endif
	}

	bool RegisterForm(RE::BSScript::IVirtualMachine* a_vm)
	{
		if (!a_vm) return false;
		a_vm->RegisterFunction("GetFormEx", "Game", GameGetFormEx, true);
#if !defined(SKYRIM_SUPPORT_AE)
		a_vm->RegisterFunction("GetFacePreset", "ActorBase", NpcGetFacePreset, true);
		a_vm->RegisterFunction("SetFacePreset", "ActorBase", NpcSetFacePreset);
		a_vm->RegisterFunction("GetHairColor", "ActorBase", NpcGetHairColor, true);
		a_vm->RegisterFunction("SetHairColor", "ActorBase", NpcSetHairColor);
		a_vm->RegisterFunction("GetColor", "ColorForm", ColorGetColor, true);
		a_vm->RegisterFunction("SetColor", "ColorForm", ColorSetColor);
		a_vm->RegisterFunction("UpdateHairColor", "Game", GameUpdateHairColor);
		a_vm->RegisterFunction("SetName", "Form", FormSetName);
		a_vm->RegisterFunction("SetDisplayName", "ObjectReference", RefSetDisplayName);
#endif
		return true;
	}
}
