// 自動の確認(SKYSHIM_SELFTEST_PAPYRUS): SexLab 対応で加えた SKSE の関数を、Papyrus の VM を通して呼び、結果を skyshim.log に書く。
// ゲームのスクリプト(Data\Scripts の SKSE の .pex)の宣言と、登録した関数が結び付いているか(「Unbound native function」にならないか)と、
// 返す値を確かめる。ゲームを始めたあと(プレイヤーがセルにいるとき)に、自動の確認のスレッドから呼ぶ。
#include "selftest_papyrus.h"

#include "events/events.h"
#include "vm_layout.h"

#include "RE/Skyrim.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>

namespace skyshim::selftest
{
	namespace
	{
		using Object = RE::BSTSmartPointer<RE::BSScript::Object>;

		struct Result
		{
			std::atomic_bool done{ false };
			std::string      text;
			Object           object;
			std::int32_t     number = 0;
		};

		std::string Describe(const RE::BSScript::Variable& a_v)
		{
			char buf[64];
			if (a_v.IsNoneObject() || a_v.IsNoneArray()) return "None";
			if (a_v.IsBool()) return a_v.GetBool() ? "true" : "false";
			if (a_v.IsInt()) { std::snprintf(buf, sizeof(buf), "%d", a_v.GetSInt()); return buf; }
			if (a_v.IsFloat()) { std::snprintf(buf, sizeof(buf), "%g", a_v.GetFloat()); return buf; }
			if (a_v.IsString()) return "\"" + std::string(a_v.GetString()) + "\"";
			if (a_v.IsArray()) {
				auto array = a_v.GetArray();
				if (!array) return "None";
				std::string out = "[";
				for (std::uint32_t i = 0; i < array->size() && i < 8; ++i) out += (i ? ", " : "") + Describe((*array)[i]);
				if (array->size() > 8) out += ", ...";
				std::snprintf(buf, sizeof(buf), "] (size %u)", static_cast<unsigned>(array->size()));
				return out + buf;
			}
			if (a_v.IsObject()) {
				auto obj = a_v.GetObject();
				std::snprintf(buf, sizeof(buf), "object(handle %016llX)", obj ? static_cast<unsigned long long>(obj->GetHandle()) : 0ull);
				return buf;
			}
			return "(unknown)";
		}

		class Capture : public RE::BSScript::IStackCallbackFunctor
		{
		public:
			explicit Capture(std::shared_ptr<Result> a_result) : _result(std::move(a_result)) {}
			void operator()(RE::BSScript::Variable a_v) override
			{
				_result->text = Describe(a_v);
				if (a_v.IsObject() && !a_v.IsNoneObject()) _result->object = a_v.GetObject();
				if (a_v.IsInt()) _result->number = a_v.GetSInt();
				_result->done.store(true);
			}
			void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

		private:
			std::shared_ptr<Result> _result;
		};

		class Checker
		{
		public:
			explicit Checker(void (*a_log)(const char*, ...)) : _log(a_log) {}

			// 静的な関数(global)を呼ぶ。a_expect が空でなければ、結果の文字列と比べる。
			std::shared_ptr<Result> Static(const char* a_class, const char* a_fn, RE::BSScript::IFunctionArguments* a_args, const char* a_expect = nullptr)
			{
				auto* vm = VMImpl(RE::SkyrimVM::GetSingleton());
				auto  result = std::make_shared<Result>();
				RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb{ new Capture(result) };
				const bool sent = vm && vm->DispatchStaticCall(a_class, a_fn, a_args, cb);
				return Finish(std::string(a_class) + "." + a_fn, sent, result, a_expect);
			}

			// オブジェクトの関数を呼ぶ(a_handle は Papyrus のハンドル)。
			std::shared_ptr<Result> Method(std::uint64_t a_handle, const char* a_class, const char* a_fn, RE::BSScript::IFunctionArguments* a_args, const char* a_expect = nullptr)
			{
				auto* vm = VMImpl(RE::SkyrimVM::GetSingleton());
				auto  result = std::make_shared<Result>();
				RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb{ new Capture(result) };
				const bool sent = vm && a_handle && vm->DispatchMethodCall(a_handle, a_class, a_fn, a_args, cb);
				return Finish(std::string(a_class) + "." + a_fn, sent, result, a_expect);
			}

			void Note(const char* a_what, bool a_ok, const std::string& a_detail)
			{
				if (!a_ok) ++_failed;
				_log("SELFTEST papyrus %s %s (%s)", a_ok ? "PASS" : "FAIL", a_what, a_detail.c_str());
			}

			int Failed() const { return _failed; }

		private:
			std::shared_ptr<Result> Finish(const std::string& a_name, bool a_sent, std::shared_ptr<Result> a_result, const char* a_expect)
			{
				using namespace std::chrono_literals;
				for (int i = 0; a_sent && i < 100 && !a_result->done.load(); ++i) std::this_thread::sleep_for(100ms);
				const bool done = a_result->done.load();
				// Papyrus の文字列は、大文字と小文字を区別せずに共有される(同じ綴りが先にあれば、その書き方で返る。SKSE でも同じ)。比べるときも区別しない。
				const bool ok = a_sent && done && (!a_expect || _stricmp(a_result->text.c_str(), a_expect) == 0);
				if (!ok) ++_failed;
				_log("SELFTEST papyrus %s %s = %s%s%s", ok ? "PASS" : "FAIL", a_name.c_str(), !a_sent ? "(not dispatched)" : !done ? "(no result in 10 s)" : a_result->text.c_str(),
					a_expect ? " expected " : "", a_expect ? a_expect : "");
				return a_result;
			}

			void (*_log)(const char*, ...);
			int _failed = 0;
		};

		std::uint64_t HandleOfObject(const Object& a_obj) { return a_obj ? a_obj->GetHandle() : 0; }
	}

	void RunPapyrusChecks(void (*a_log)(const char*, ...))
	{
		Checker c(a_log);
		using RE::MakeFunctionArguments;

		// StringUtil
		c.Static("StringUtil", "Find", MakeFunctionArguments(std::string("Hello World"), std::string("WORLD"), std::int32_t(0)), "6");
		c.Static("StringUtil", "GetNthChar", MakeFunctionArguments(std::string("abc"), std::int32_t(1)), "\"b\"");
		c.Static("StringUtil", "Split", MakeFunctionArguments(std::string("a,b,,c"), std::string(",")), "[\"a\", \"b\", \"c\"] (size 3)");
		c.Static("StringUtil", "AsOrd", MakeFunctionArguments(std::string("A")), "65");
		c.Static("StringUtil", "AsChar", MakeFunctionArguments(std::int32_t(66)), "\"B\"");
		c.Static("StringUtil", "IsDigit", MakeFunctionArguments(std::string("7")), "true");

		// Utility
		c.Static("Utility", "CreateIntArray", MakeFunctionArguments(std::int32_t(5), std::int32_t(7)), "[7, 7, 7, 7, 7] (size 5)");
		c.Static("Utility", "CreateStringArray", MakeFunctionArguments(std::int32_t(2), std::string("x")), "[\"x\", \"x\"] (size 2)");
		c.Static("Utility", "CreateBoolArray", MakeFunctionArguments(std::int32_t(200), false));
		c.Static("Utility", "ResizeIntArray", MakeFunctionArguments(std::vector<std::int32_t>{ 1, 2 }, std::int32_t(4), std::int32_t(9)), "[1, 2, 9, 9] (size 4)");
		c.Static("Utility", "CreateFormArray", MakeFunctionArguments(std::int32_t(2), static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton())));

		// その他の静的な関数
		c.Static("Armor", "GetMaskForSlot", MakeFunctionArguments(std::int32_t(32)), "4");
		c.Static("SKSE", "GetPluginVersion", MakeFunctionArguments(std::string("NoSuchPlugin")), "-1");
		c.Static("Game", "GetModByName", MakeFunctionArguments(std::string("Skyrim.esm")), "0");
		c.Static("Game", "GetModByName", MakeFunctionArguments(std::string("NoSuchFile.esp")), "255");
		c.Static("Game", "GetModName", MakeFunctionArguments(std::int32_t(0)), "\"Skyrim.esm\"");
		c.Static("Game", "GetCameraState", MakeFunctionArguments());  // SKSE の Game.pex は Camera.GetCameraState を呼ぶ
		auto race = c.Static("Race", "GetRace", MakeFunctionArguments(std::string("NordRace")));
		c.Note("Race.GetRace(NordRace) is an object", static_cast<bool>(race->object), race->text);
		c.Static("Race", "GetRace", MakeFunctionArguments(std::string("NoSuchRace")), "None");
		c.Static("Input", "IsKeyPressed", MakeFunctionArguments(std::int32_t(0x3B)), "false");
		c.Static("Input", "GetNumKeysPressed", MakeFunctionArguments());

		// ModEvent(受け取るスクリプトは無いので、作成と送信が通ることだけ)
		auto ev = c.Static("ModEvent", "Create", MakeFunctionArguments(std::string("SkyshimCustom")));
		c.Note("ModEvent.Create returns a handle", ev->number > 0, ev->text);
		c.Static("ModEvent", "PushInt", MakeFunctionArguments(std::int32_t(ev->number), std::int32_t(5)));
		c.Static("ModEvent", "PushString", MakeFunctionArguments(std::int32_t(ev->number), std::string("s")));
		c.Static("ModEvent", "Send", MakeFunctionArguments(std::int32_t(ev->number)), "true");
		c.Static("ModEvent", "Send", MakeFunctionArguments(std::int32_t(ev->number)), "false");  // 送ったあとの番号は無効

		// Quest と Alias(メインクエストの最初のクエスト MQ101)
		auto quest = c.Static("Quest", "GetQuest", MakeFunctionArguments(std::string("MQ101")));
		c.Note("Quest.GetQuest(MQ101) is an object", static_cast<bool>(quest->object), quest->text);
		const auto qh = HandleOfObject(quest->object);
		c.Method(qh, "Quest", "GetID", MakeFunctionArguments(), "\"MQ101\"");
		auto num = c.Method(qh, "Quest", "GetNumAliases", MakeFunctionArguments());
		c.Note("Quest.GetNumAliases > 0", num->number > 0, num->text);
		c.Method(qh, "Quest", "GetAliases", MakeFunctionArguments());
		auto alias = c.Method(qh, "Quest", "GetNthAlias", MakeFunctionArguments(std::int32_t(0)));
		c.Note("Quest.GetNthAlias(0) is an object", static_cast<bool>(alias->object), alias->text);
		const auto ah = HandleOfObject(alias->object);
		auto name = c.Method(ah, "Alias", "GetName", MakeFunctionArguments());
		if (name->text.size() > 2) {
			auto byName = c.Method(qh, "Quest", "GetAliasByName", MakeFunctionArguments(name->text.substr(1, name->text.size() - 2)));
			c.Note("Quest.GetAliasByName finds the same alias", HandleOfObject(byName->object) == ah, byName->text);
		}
		// Alias からのイベントの登録と解除
		c.Method(ah, "Alias", "RegisterForModEvent", MakeFunctionArguments(std::string("SkyshimAlias"), std::string("OnSkyshimAlias")));
		const auto regs = events::DescribeRegistrations();
		c.Note("Alias.RegisterForModEvent registered", regs.find("modevent:SkyshimAlias=1") != std::string::npos, regs);
		c.Method(ah, "Alias", "UnregisterForAllModEvents", MakeFunctionArguments());
		const auto regs2 = events::DescribeRegistrations();
		c.Note("Alias.UnregisterForAllModEvents removed it", regs2.find("SkyshimAlias") == std::string::npos, regs2);

		// プレイヤー(Actor、ObjectReference、Form)
		auto*      player = RE::PlayerCharacter::GetSingleton();
		const auto ph = events::HandleOf(player);
		c.Method(ph, "Actor", "GetSpellCount", MakeFunctionArguments());
		c.Method(ph, "Actor", "IsSwimming", MakeFunctionArguments(), "false");
		c.Method(ph, "Actor", "SetExpressionPhoneme", MakeFunctionArguments(std::int32_t(1), 0.5f));
		c.Method(ph, "Actor", "SetExpressionModifier", MakeFunctionArguments(std::int32_t(2), 0.5f));
		c.Method(ph, "Actor", "ResetExpressionOverrides", MakeFunctionArguments());
		c.Method(ph, "Actor", "SheatheWeapon", MakeFunctionArguments());
		c.Method(ph, "ObjectReference", "GetDisplayName", MakeFunctionArguments());
		c.Method(ph, "ObjectReference", "GetNumItems", MakeFunctionArguments());
		c.Method(ph, "ObjectReference", "GetContainerForms", MakeFunctionArguments());
		c.Method(ph, "Form", "RegisterForCrosshairRef", MakeFunctionArguments());
		const auto regs3 = events::DescribeRegistrations();
		c.Note("Form.RegisterForCrosshairRef registered", regs3.find("crosshair=1") != std::string::npos, regs3);
		c.Method(ph, "Form", "UnregisterForCrosshairRef", MakeFunctionArguments());
		c.Method(ph, "Form", "RegisterForKey", MakeFunctionArguments(std::int32_t(57)));
		c.Method(ph, "Form", "UnregisterForAllKeys", MakeFunctionArguments());
		const auto regs4 = events::DescribeRegistrations();
		c.Note("Form.UnregisterForAllKeys removed the key", regs4.find("key:57") == std::string::npos, regs4);

		// 呪文の効果(Flames 0x00012FCD)
		if (auto* flames = RE::TESForm::LookupByID(0x00012FCD)) {
			const auto sh = events::HandleOf(flames);
			const auto count = std::to_string(flames->As<RE::SpellItem>() ? flames->As<RE::SpellItem>()->effects.size() : 0);
			c.Method(sh, "Spell", "GetNumEffects", MakeFunctionArguments(), count.c_str());  // フォームの効果の数と同じか
			auto effect = c.Method(sh, "Spell", "GetNthEffectMagicEffect", MakeFunctionArguments(std::int32_t(0)));
			c.Note("Spell.GetNthEffectMagicEffect(0) is an object", static_cast<bool>(effect->object), effect->text);
		}

		// Enhanced Character Edit と AddItemMenuSE が使う関数(form_api.cpp)。書き換えたものは、元の値に戻す。
		c.Static("Game", "GetFormEx", MakeFunctionArguments(std::int32_t(0x14)));
		if (auto* npc = player ? player->GetActorBase() : nullptr) {
			const auto nh = events::HandleOf(npc);
			auto preset = c.Method(nh, "ActorBase", "GetFacePreset", MakeFunctionArguments(std::int32_t(0)));
			const std::int32_t original = preset->number;
			c.Method(nh, "ActorBase", "SetFacePreset", MakeFunctionArguments(std::int32_t(5), std::int32_t(0)));
			c.Method(nh, "ActorBase", "GetFacePreset", MakeFunctionArguments(std::int32_t(0)), "5");
			if (original >= 0) c.Method(nh, "ActorBase", "SetFacePreset", MakeFunctionArguments(std::int32_t(original), std::int32_t(0)));
			auto hair = c.Method(nh, "ActorBase", "GetHairColor", MakeFunctionArguments());
			if (const auto hh = HandleOfObject(hair->object)) {
				auto color = c.Method(hh, "ColorForm", "GetColor", MakeFunctionArguments());
				c.Method(hh, "ColorForm", "SetColor", MakeFunctionArguments(std::int32_t(0x00102030)));
				c.Method(hh, "ColorForm", "GetColor", MakeFunctionArguments(), "1056816");  // 0x00102030
				c.Method(hh, "ColorForm", "SetColor", MakeFunctionArguments(std::int32_t(color->number)));
				c.Method(nh, "ActorBase", "SetHairColor", MakeFunctionArguments(static_cast<RE::BGSColorForm*>(npc->headRelatedData->hairColor)));
				c.Static("Game", "UpdateHairColor", MakeFunctionArguments());
			}
		}
		// 名前の変更(鉄のダガー 0x0001397E。変えて、確かめて、戻す)
		if (auto* dagger = RE::TESForm::LookupByID(0x0001397E)) {
			const auto dh = events::HandleOf(dagger);
			auto before = c.Method(dh, "Form", "GetName", MakeFunctionArguments());
			c.Method(dh, "Form", "SetName", MakeFunctionArguments(std::string("SkyshimDagger")));
			c.Method(dh, "Form", "GetName", MakeFunctionArguments(), "\"SkyshimDagger\"");
			if (before->text.size() >= 2) c.Method(dh, "Form", "SetName", MakeFunctionArguments(before->text.substr(1, before->text.size() - 2)));
		}
		c.Method(ph, "ObjectReference", "SetDisplayName", MakeFunctionArguments(std::string("SkyshimPlayer"), false));
		c.Method(ph, "ObjectReference", "GetDisplayName", MakeFunctionArguments(), "\"SkyshimPlayer\"");

		// SOS(Schlongs of Skyrim)が使う関数。部位のマスクは、鉄の鎧(0x00012E49)とその最初の ArmorAddon にスロット 52 を足して、確かめて、戻す。
		c.Static("NetImmerse", "HasNode", MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(player), std::string("NPC Head [Head]"), false), "true");
		c.Static("NetImmerse", "HasNode", MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(player), std::string("SkyshimNoSuchNode"), false), "false");
		c.Method(ph, "Actor", "QueueNiNodeUpdate", MakeFunctionArguments());
		if (auto* cuirass = RE::TESForm::LookupByID<RE::TESObjectARMO>(0x00012E49)) {
			constexpr std::int32_t slot52 = 0x00400000;
			// フォームのハンドルを作るだけでは、Armor や ArmorAddon の関数を呼べない(not dispatched。その型で結び付いたオブジェクトが無い)。
			// Game.GetFormEx で受け取っても、戻り値の型(TESForm*)のとおり Form 型のオブジェクトになるので、やはり呼べない。
			// CommonLib はポインターの静的な型でオブジェクトを作るので、TESObjectARMO* / TESObjectARMA* のまま値に詰め、そのオブジェクトを持ったまま呼ぶ。
			const auto             check = [&](auto* a_form, const char* a_class, std::int32_t a_mask) {
				RE::BSScript::Variable var;
				RE::BSScript::PackValue(std::addressof(var), a_form);
				const Object obj = var.IsObject() ? var.GetObject() : nullptr;
				const auto   h = HandleOfObject(obj);
				const auto added = std::to_string(a_mask | slot52);
				const auto original = std::to_string(a_mask & ~slot52);
				c.Method(h, a_class, "AddSlotToMask", MakeFunctionArguments(std::int32_t(slot52)), added.c_str());
				c.Method(h, a_class, "GetSlotMask", MakeFunctionArguments(), added.c_str());
				c.Method(h, a_class, "RemoveSlotFromMask", MakeFunctionArguments(std::int32_t(slot52)), original.c_str());
				if (a_mask & slot52) c.Method(h, a_class, "AddSlotToMask", MakeFunctionArguments(std::int32_t(slot52)));  // 元から付いていたなら戻す
			};
			check(cuirass, "Armor", static_cast<std::int32_t>(cuirass->GetSlotMask()));
			const auto ch = events::HandleOf(cuirass);
			c.Method(ch, "Form", "HasKeywordString", MakeFunctionArguments(std::string("ArmorCuirass")), "true");  // Keyword.GetKeyword を通る
			c.Method(ch, "Form", "HasKeywordString", MakeFunctionArguments(std::string("SkyshimNoSuchKeyword")), "false");
			if (!cuirass->armorAddons.empty() && cuirass->armorAddons[0]) {
				auto* addon = cuirass->armorAddons[0];
				check(addon, "ArmorAddon", static_cast<std::int32_t>(addon->GetSlotMask()));
			}
		}

		// CustomMenu(UIExtensions の listmenu.swf を開いて、閉じる)と UI の読み書き
		c.Static("UI", "OpenCustomMenu", MakeFunctionArguments(std::string("listmenu"), std::int32_t(0)));
		std::this_thread::sleep_for(std::chrono::seconds(3));
		c.Static("UI", "IsMenuOpen", MakeFunctionArguments(std::string("CustomMenu")), "true");
		c.Static("UI", "SetBool", MakeFunctionArguments(std::string("CustomMenu"), std::string("_root.skyshimTest"), true));
		std::this_thread::sleep_for(std::chrono::seconds(1));
		c.Static("UI", "GetBool", MakeFunctionArguments(std::string("CustomMenu"), std::string("_root.skyshimTest")), "true");
		c.Static("UI", "InvokeForm", MakeFunctionArguments(std::string("CustomMenu"), std::string("_root.skyshimNoSuchFunction"), static_cast<RE::TESForm*>(player)));
		c.Static("UI", "InvokeBoolA", MakeFunctionArguments(std::string("CustomMenu"), std::string("_root.skyshimNoSuchFunction"), std::vector<bool>{ true, false }));
		c.Static("UI", "CloseCustomMenu", MakeFunctionArguments());
		std::this_thread::sleep_for(std::chrono::seconds(2));
		c.Static("UI", "IsMenuOpen", MakeFunctionArguments(std::string("CustomMenu")), "false");

		a_log("SELFTEST papyrus checks finished: %d failed", c.Failed());
	}
}
