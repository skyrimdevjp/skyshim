// Bug Fixes SSE(作者: KernalsEgg)を、作者の許可を得て取り込んだもの。SE 用のビルドは 1.5.97(版 6 のソース)、AE 用のビルドは 1.7.104
// (同じ 4 つの修正。ID とオフセットは、作者の AE 用のソース(版 10)のもので、1.7.104 の実行ファイルで同じ命令があることを確かめた)。
// 元は BugFixesSSE\SourceFiles\Fixes\*.cpp と、作者の共通ライブラリ(Shared)の一部。Skyshim では、ゲームの構造体は CommonLibSSE-NG のもの
// (配置は Shared と同じ)を使い、書き換え先の ID、オフセット、確認するバイト列、置くコードのバイト列は、元と同じにしてある。
// 元との違い: 設定ファイルが無いときは 4 つとも有効(元は、設定ファイルが無いと何も入れない。配布物の設定ファイルは 4 つとも true)。
#include "bugfixes.h"

#include "RE/Skyrim.h"
#include "REL/Relocation.h"
#include "SKSE/SKSE.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace skyshim::bugfixes
{
	namespace
	{
		LogFn g_log = nullptr;
		bool  g_active = false;

		void Log(const char* a_fmt, auto... a_args)
		{
			if (g_log) g_log(a_fmt, a_args...);
		}

		// ---- 設定(Data\SKSE\Plugins\BugFixesSSE.json。元と同じファイル、同じキー) ----
		struct Settings
		{
			bool magicEffectConditions = true;
			bool movementSpeed = true;
			bool enchantedItems = true;
			bool itemStacks = true;
			bool fileFound = false;
		};

		// /* */ と // のコメントを落とす(元は、コメントを許す設定で nlohmann::json に読ませている)。
		std::string StripComments(const std::string& a_text)
		{
			std::string out;
			bool        inString = false;
			for (std::size_t i = 0; i < a_text.size(); ++i) {
				const char c = a_text[i];
				if (inString) {
					out.push_back(c);
					if (c == '\\' && i + 1 < a_text.size()) out.push_back(a_text[++i]);
					else if (c == '"') inString = false;
				} else if (c == '"') {
					inString = true;
					out.push_back(c);
				} else if (c == '/' && i + 1 < a_text.size() && a_text[i + 1] == '*') {
					const auto end = a_text.find("*/", i + 2);
					if (end == std::string::npos) break;
					i = end + 1;
				} else if (c == '/' && i + 1 < a_text.size() && a_text[i + 1] == '/') {
					const auto end = a_text.find('\n', i + 2);
					if (end == std::string::npos) break;
					i = end;
				} else {
					out.push_back(c);
				}
			}
			return out;
		}

		// "キー" : true / false を探す。キーの名前はファイルの中で重ならないので、入れ子は追わない。
		void ReadBool(const std::string& a_text, const char* a_key, bool& a_value)
		{
			const std::string quoted = std::string("\"") + a_key + "\"";
			auto              pos = a_text.find(quoted);
			if (pos == std::string::npos) return;
			pos = a_text.find_first_not_of(" \t\r\n", pos + quoted.size());
			if (pos == std::string::npos || a_text[pos] != ':') return;
			pos = a_text.find_first_not_of(" \t\r\n", pos + 1);
			if (pos == std::string::npos) return;
			if (a_text.compare(pos, 4, "true") == 0) a_value = true;
			else if (a_text.compare(pos, 5, "false") == 0) a_value = false;
		}

		Settings LoadSettings()
		{
			Settings      settings;
			std::ifstream in("Data/SKSE/Plugins/BugFixesSSE.json", std::ios::binary);
			if (!in) return settings;
			settings.fileFound = true;
			const std::string text = StripComments(std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
			ReadBool(text, "magicEffectConditions", settings.magicEffectConditions);
			ReadBool(text, "movementSpeed", settings.movementSpeed);
			ReadBool(text, "enchantedItems", settings.enchantedItems);
			ReadBool(text, "itemStacks", settings.itemStacks);
			return settings;
		}

		// ---- 書き換えの道具(元の Shared\Utility の Memory、Assembly、Trampoline に当たるもの) ----
		constexpr int kAny = -1;

		// 書き換える前に、その場所の命令が想定どおりかを確かめる(kAny は何でもよい)。違えば、その修正は入れない。
		bool MatchPattern(const char* a_name, std::uintptr_t a_address, std::initializer_list<int> a_pattern)
		{
			const auto* p = reinterpret_cast<const std::uint8_t*>(a_address);
			for (const int b : a_pattern) {
				if (b != kAny && *p != static_cast<std::uint8_t>(b)) {
					Log("BUG_FIXES unexpected pattern at SkyrimSE.exe+0x%llX (%s); this fix is not installed", static_cast<unsigned long long>(a_address - REL::Module::get().base()), a_name);
					return false;
				}
				++p;
			}
			return true;
		}

		std::uintptr_t ReadRelativeCall(std::uintptr_t a_address)
		{
			return a_address + 5 + *reinterpret_cast<const std::int32_t*>(a_address + 1);
		}

		void SafeWriteRelativeCall(std::uintptr_t a_address, std::uintptr_t a_function)
		{
#pragma pack(push, 1)
			struct
			{
				std::uint8_t call{ 0xE8 };
				std::int32_t relative32{ 0 };
			} code;
#pragma pack(pop)
			code.relative32 = static_cast<std::int32_t>(a_function - (a_address + sizeof(code)));
			REL::safe_write(a_address, &code, sizeof(code));
		}

		void SafeWriteAbsoluteJump(std::uintptr_t a_address, std::uintptr_t a_function)
		{
#pragma pack(push, 1)
			struct
			{
				std::uint8_t  jump{ 0xFF };
				std::uint8_t  modRm{ 0x25 };
				std::int32_t  relative32{ 0 };
				std::uint64_t absolute64{ 0 };
			} code;
#pragma pack(pop)
			code.absolute64 = a_function;
			REL::safe_write(a_address, &code, sizeof(code));
		}

		// 実行ファイルの近くに確保した中継メモリ(相対の call が届く範囲)。置くコードは、MovementSpeed の 162 バイトと、ItemStacks の 41 バイト × 2。
		SKSE::Trampoline& Trampoline()
		{
			static SKSE::Trampoline trampoline;
			static bool             created = false;
			if (!created) {
				created = true;
				trampoline.create(512);
			}
			return trampoline;
		}

		// コードを中継メモリに置き、a_address の 5 バイトを、そこへの call に書き換える(置いたコードは ret で戻る)。
		void RelativeCallBranch(std::uintptr_t a_address, const std::vector<std::uint8_t>& a_code)
		{
			auto* const memory = Trampoline().allocate(a_code.size());
			std::memcpy(memory, a_code.data(), a_code.size());
			SafeWriteRelativeCall(a_address, reinterpret_cast<std::uintptr_t>(memory));
		}

		// ---- 修正 1: 魔法効果の条件(ActiveEffect::UpdateConditions を置き換える) ----
		// 経過時間の小数の誤差で、条件の更新が飛ばされることがある。効果ごとの空き領域(+0x8C)に、前回の更新からの時間を持たせて数える。
		namespace MagicEffectConditions
		{
			// 元の Shared の FindAppropriateDisplaceEffect と同じ。
			class FindAppropriateDisplaceEffect final : public RE::MagicTarget::ForEachActiveEffectVisitor
			{
			public:
				RE::BSContainer::ForEachResult Accept(RE::ActiveEffect* a_activeEffect) override
				{
					if (a_activeEffect && a_activeEffect->flags.none(RE::ActiveEffect::Flag::kInactive)) {
						auto* const spell = a_activeEffect->spell;

						if (spell == this->displacementSpell || (spell->GetSpellType() == RE::MagicSystem::SpellType::kPotion && static_cast<RE::AlchemyItem*>(spell)->data.addictionItem == this->addiction)) {
							this->displace = true;

							return RE::BSContainer::ForEachResult::kStop;
						}
					}

					this->displace = false;

					return RE::BSContainer::ForEachResult::kContinue;
				}

				RE::MagicItem* displacementSpell{ nullptr };
				RE::SpellItem* addiction{ nullptr };
				bool           displace{ false };
			};

			bool ShouldDisplace(const RE::ActiveEffect* a_activeEffect)
			{
				auto* const magicTarget = a_activeEffect->target;

				if (!magicTarget) {
					return false;
				}

				FindAppropriateDisplaceEffect findAppropriateDisplaceEffect;
				findAppropriateDisplaceEffect.displacementSpell = a_activeEffect->displacementSpell;
				findAppropriateDisplaceEffect.addiction = static_cast<RE::SpellItem*>(a_activeEffect->spell);
				findAppropriateDisplaceEffect.displace = false;

				// 元の MagicTarget::VisitActiveEffects と同じ(効果の一覧を順に渡し、kContinue でなければ止める)。
				if (auto* const activeEffects = magicTarget->GetActiveEffectList()) {
					for (auto* const activeEffect : *activeEffects) {
						if (findAppropriateDisplaceEffect.Accept(activeEffect) != RE::BSContainer::ForEachResult::kContinue) {
							break;
						}
					}
				}

				return findAppropriateDisplaceEffect.displace;
			}

			float ActiveEffectConditionUpdateInterval()
			{
				// ゲーム設定 fActiveEffectConditionUpdateInterval
#if defined(SKYRIM_SUPPORT_AE)
				// 作者の AE 用のソースと同じく、名前で引く。
				auto* const       collection = RE::GameSettingCollection::GetSingleton();
				const auto* const setting = collection ? collection->GetSetting("fActiveEffectConditionUpdateInterval") : nullptr;
#else
				// Setting の実体(SkyrimSE.exe + 0x1DE5258)
				const auto* const setting = reinterpret_cast<const RE::Setting*>(REL::ID(506258).address());
#endif
				const auto activeEffectConditionUpdateInterval = setting ? setting->data.f : 1.0F;

				return activeEffectConditionUpdateInterval > 0.0001F ? activeEffectConditionUpdateInterval : 1.0F;
			}

			void UpdateConditions(RE::ActiveEffect* a_activeEffect, float a_deltaTime, bool a_forceUpdate)
			{
				using Conditions = RE::ActiveEffect::ConditionStatus;

				// a_activeEffect != nullptr

				if (a_activeEffect->conditionStatus.get() == Conditions::kNA) {
					return;
				}

				auto& timer = reinterpret_cast<float&>(a_activeEffect->pad8C);

				if ((a_activeEffect->flags.all(RE::ActiveEffect::Flag::kHasConditions) || a_activeEffect->displacementSpell) && a_activeEffect->target && a_activeEffect->target->GetTargetStatsObject()) {
					if (!a_forceUpdate) {
						if (a_activeEffect->elapsedSeconds <= 0.0F) {
							timer = a_deltaTime;

							return;
						}

						static const auto activeEffectConditionUpdateInterval = ActiveEffectConditionUpdateInterval();

						if (timer > 0.0F && timer < activeEffectConditionUpdateInterval) {
							timer += a_deltaTime;

							return;
						}
					}

					timer = a_deltaTime;

					auto* const subject = a_activeEffect->target->GetTargetStatsObject();
					auto* const target = a_activeEffect->caster.get().get();

					a_activeEffect->conditionStatus = a_activeEffect->effect->conditions.IsTrue(subject, target) && !ShouldDisplace(a_activeEffect) ? Conditions::kTrue : Conditions::kFalse;
				} else {
					a_activeEffect->conditionStatus = Conditions::kNA;
				}
			}

			bool Fix()
			{
				// ActiveEffect::UpdateConditions / EvaluateConditions (1.5.97: SkyrimSE.exe + 0x53E3E0)
				const auto address = RELOCATION_ID(33287, 34062).address();
				SafeWriteAbsoluteJump(address, reinterpret_cast<std::uintptr_t>(&UpdateConditions));
				return true;
			}
		}

		// ---- 修正 2: 移動速度(Actor::UpdateMovementSpeed の、移動の種類の比較) ----
		// 元の比較は先頭の 8 バイトだけを見る。残りの項目も比べるコードに差し替えて、速度が変わったときに更新されるようにする。
		namespace MovementSpeed
		{
			bool Fix()
			{
				// Actor::UpdateMovementSpeed (1.5.97: SkyrimSE.exe + 0x60E540)
#if defined(SKYRIM_SUPPORT_AE)
				const auto address = REL::ID(38019).address() + 0xA6;
#else
				const auto address = REL::ID(36991).address() + 0xA8;
#endif

				if (!MatchPattern("movementSpeed", address, {
						0x48, 0x8B, 0x44, 0x24, 0x30,  // mov rax, [rsp+30]
						0x48, 0x39, 0x44, 0x24, 0x70   // cmp [rsp+70], rax
					})) {
					return false;
				}

				RelativeCallBranch(address + 0x5, {
					0x48, 0x39, 0x44, 0x24, 0x78,              // cmp [rsp+78], rax
					0x0F, 0x85, 0x96, 0x00, 0x00, 0x00,        // jne 96
					0x8B, 0x44, 0x24, 0x40,                    // mov eax, [rsp+40]
					0x39, 0x84, 0x24, 0x80, 0x00, 0x00, 0x00,  // cmp [rsp+80], eax
					0x0F, 0x85, 0x80, 0x00, 0x00, 0x00,        // jne 80
					0x8B, 0x44, 0x24, 0x44,                    // mov eax, [rsp+44]
					0x39, 0x84, 0x24, 0x84, 0x00, 0x00, 0x00,  // cmp [rsp+84], eax
					0x75, 0x73,                                // jne 73
					0x8B, 0x44, 0x24, 0x48,                    // mov eax, [rsp+48]
					0x39, 0x84, 0x24, 0x88, 0x00, 0x00, 0x00,  // cmp [rsp+88], eax
					0x75, 0x66,                                // jne 66
					0x8B, 0x44, 0x24, 0x4C,                    // mov eax, [rsp+4C]
					0x39, 0x84, 0x24, 0x8C, 0x00, 0x00, 0x00,  // cmp [rsp+8C], eax
					0x75, 0x59,                                // jne 59
					0x8B, 0x44, 0x24, 0x50,                    // mov eax, [rsp+50]
					0x39, 0x84, 0x24, 0x90, 0x00, 0x00, 0x00,  // cmp [rsp+90], eax
					0x75, 0x4C,                                // jne 4C
					0x8B, 0x44, 0x24, 0x54,                    // mov eax, [rsp+54]
					0x39, 0x84, 0x24, 0x94, 0x00, 0x00, 0x00,  // cmp [rsp+94], eax
					0x75, 0x3F,                                // jne 3F
					0x8B, 0x44, 0x24, 0x58,                    // mov eax, [rsp+58]
					0x39, 0x84, 0x24, 0x98, 0x00, 0x00, 0x00,  // cmp [rsp+98], eax
					0x75, 0x32,                                // jne 32
					0x8B, 0x44, 0x24, 0x5C,                    // mov eax, [rsp+5C]
					0x39, 0x84, 0x24, 0x9C, 0x00, 0x00, 0x00,  // cmp [rsp+9C], eax
					0x75, 0x25,                                // jne 25
					0x8B, 0x44, 0x24, 0x60,                    // mov eax, [rsp+60]
					0x39, 0x84, 0x24, 0xA0, 0x00, 0x00, 0x00,  // cmp [rsp+A0], eax
					0x75, 0x18,                                // jne 18
					0x8B, 0x44, 0x24, 0x64,                    // mov eax, [rsp+64]
					0x39, 0x84, 0x24, 0xA4, 0x00, 0x00, 0x00,  // cmp [rsp+A4], eax
					0x75, 0x0B,                                // jne B
					0x8B, 0x44, 0x24, 0x68,                    // mov eax, [rsp+68]
					0x39, 0x84, 0x24, 0xA8, 0x00, 0x00, 0x00,  // cmp [rsp+A8], eax
					0x48, 0x8B, 0x44, 0x24, 0x38,              // mov rax, [rsp+38]
					0xC3                                       // ret
				});
				return true;
			}
		}

		// ---- 修正 3 と 4: 話術の経験値(売買の処理。SkyrimSE.exe + 0x8528D0) ----
		namespace SpeechExperience
		{
			// BarterMenu::ItemSelect(オフセットは SE と AE で同じ)
			std::uintptr_t BuyAddress() { return RELOCATION_ID(50007, 50951).address() + 0xD1; }
			std::uintptr_t GetItemCountAddress() { return RELOCATION_ID(50007, 50951).address() + 0x53; }
			std::uintptr_t SellAddress() { return RELOCATION_ID(50007, 50951).address() + 0x1BE; }

			bool MatchBuy() { return MatchPattern("speechExperience (buy)", BuyAddress(), { 0xE8, kAny, kAny, kAny, kAny }); }                                    // call InventoryEntryData::GetBaseValue
			bool MatchGetItemCount() { return MatchPattern("speechExperience (item count)", GetItemCountAddress(), { 0x4C, 0x89, 0xB4, 0x24, 0xD0, 0x00, 0x00, 0x00 }); }  // mov [rsp+D0], r14
			bool MatchSell() { return MatchPattern("speechExperience (sell)", SellAddress(), { 0xE8, kAny, kAny, kAny, kAny }); }                                 // call InventoryEntryData::GetBaseValue

			// エンチャントの価値も数える(基本の価値の代わりに、エンチャントを含む価値を使う)。
			bool FixEnchantedItems()
			{
				if (!MatchBuy() || !MatchSell()) {
					return false;
				}

				// InventoryEntryData::GetValue (1.5.97: SkyrimSE.exe + 0x1D66E0)
				const auto getValue = RELOCATION_ID(15757, 15995).address();
				SafeWriteRelativeCall(BuyAddress(), getValue);
				SafeWriteRelativeCall(SellAddress(), getValue);
				return true;
			}

			// まとめて売買したとき、個数ぶんを数える(1 個ぶんの価値に、個数を掛ける)。FixEnchantedItems のあとに入れる。
			bool FixItemStacks()
			{
				if (!MatchBuy() || !MatchGetItemCount() || !MatchSell()) {
					return false;
				}

				for (const auto address : { BuyAddress(), SellAddress() }) {
					const auto                function = ReadRelativeCall(address);  // いまの呼び出し先(FixEnchantedItems が入っていれば GetValue)
					std::vector<std::uint8_t> code{
						0x48, 0x83, 0xEC, 0x28,                          // sub rsp, 28
						0xFF, 0x15, 0x02, 0x00, 0x00, 0x00, 0xEB, 0x08,  // call [rip+2] / jmp +8
						0, 0, 0, 0, 0, 0, 0, 0,                          // (呼び出し先のアドレス)
						0x0F, 0x57, 0xC9,                                // xorps xmm1, xmm1
						0xF3, 0x0F, 0x2A, 0x8C, 0x24, 0x00, 0x01, 0x00, 0x00,  // cvtsi2ss xmm1, [rsp+100] (D0 + 8 + 28)
						0xF3, 0x0F, 0x59, 0xC1,                          // mulss xmm0, xmm1
						0x48, 0x83, 0xC4, 0x28,                          // add rsp, 28
						0xC3                                             // ret
					};
					std::memcpy(code.data() + 12, &function, sizeof(function));
					RelativeCallBranch(address, code);
				}
				return true;
			}
		}
	}

	bool Install(LogFn a_log)
	{
		g_log = a_log;
		if (g_active) return true;

#if defined(SKYRIM_SUPPORT_AE)
		const bool supported = REL::Module::get().version() == REL::Version(1, 7, 104, 0);
#else
		const bool supported = REL::Module::get().version() == SKSE::RUNTIME_SSE_1_5_97;
#endif
		if (!supported) {
			Log("BUG_FIXES=off (built-in Bug Fixes SSE supports 1.5.97 (SE build) and 1.7.104 (AE build) only)");
			return false;
		}

		auto settings = LoadSettings();

		if (settings.magicEffectConditions) settings.magicEffectConditions = MagicEffectConditions::Fix();
		if (settings.movementSpeed) settings.movementSpeed = MovementSpeed::Fix();
		if (settings.enchantedItems) settings.enchantedItems = SpeechExperience::FixEnchantedItems();
		// Must be installed after EnchantedItems
		if (settings.itemStacks) settings.itemStacks = SpeechExperience::FixItemStacks();

		g_active = settings.magicEffectConditions || settings.movementSpeed || settings.enchantedItems || settings.itemStacks;
		Log("BUG_FIXES=%s (built-in Bug Fixes SSE; magicEffectConditions=%d movementSpeed=%d enchantedItems=%d itemStacks=%d; settings file %s)",
			g_active ? "PASS" : "off", settings.magicEffectConditions ? 1 : 0, settings.movementSpeed ? 1 : 0, settings.enchantedItems ? 1 : 0, settings.itemStacks ? 1 : 0,
			settings.fileFound ? "Data/SKSE/Plugins/BugFixesSSE.json" : "absent (defaults: all on)");
		return g_active;
	}

	bool Active() { return g_active; }

	void DumpState(LogFn a_log)
	{
		if (!a_log) return;
		const auto base = REL::Module::get().base();
		const auto hex = [](std::uintptr_t a_address, std::size_t a_count) {
			std::string out;
			char        buf[4];
			for (std::size_t i = 0; i < a_count; ++i) {
				snprintf(buf, sizeof(buf), "%02X", *reinterpret_cast<const std::uint8_t*>(a_address + i));
				out += buf;
			}
			return out;
		};
		// アドレスを「SkyrimSE.exe+オフセット」か「(実行ファイルの外)」にする。実行ファイルの外のアドレスは起動ごとに変わるので、値は出さない。
		const auto where = [&](std::uintptr_t a_address) {
			char buf[64];
			if (a_address >= base && a_address - base < 0x4000000) snprintf(buf, sizeof(buf), "SkyrimSE.exe+0x%llX", static_cast<unsigned long long>(a_address - base));
			else snprintf(buf, sizeof(buf), "(outside the exe)");
			return std::string(buf);
		};

		// 1. ActiveEffect::UpdateConditions の先頭 6 バイト(FF25 00000000 なら、絶対アドレスへの jmp に置き換わっている)
		const auto update = RELOCATION_ID(33287, 34062).address();
		a_log("BUG_FIXES_DIAG magicEffectConditions head=%s", hex(update, 6).c_str());

		// 2. 移動の種類の比較(+0xA8 の 10 バイト。後ろの 5 バイトが call なら、呼び出し先の 162 バイトも出す)
#if defined(SKYRIM_SUPPORT_AE)
		const auto movement = REL::ID(38019).address() + 0xA6;
#else
		const auto movement = REL::ID(36991).address() + 0xA8;
#endif
		a_log("BUG_FIXES_DIAG movementSpeed site=%s", hex(movement, 10).c_str());
		if (*reinterpret_cast<const std::uint8_t*>(movement + 5) == 0xE8) {
			const auto code = ReadRelativeCall(movement + 5);
			a_log("BUG_FIXES_DIAG movementSpeed code@%s=%s", where(code).c_str(), hex(code, 162).c_str());
		}

		// 3 と 4. 売買の 2 か所の call(呼び出し先が実行ファイルの中なら、その場所。外なら、置かれたコードの 41 バイト。中のアドレスは場所に直す)
		const auto buy = RELOCATION_ID(50007, 50951).address() + 0xD1;
		const auto sell = RELOCATION_ID(50007, 50951).address() + 0x1BE;
		for (const auto& [name, address] : { std::pair{ "buy", buy }, std::pair{ "sell", sell } }) {
			if (*reinterpret_cast<const std::uint8_t*>(address) != 0xE8) {
				a_log("BUG_FIXES_DIAG speechExperience %s site=%s (not a call)", name, hex(address, 5).c_str());
				continue;
			}
			const auto target = ReadRelativeCall(address);
			if (target >= base && target - base < 0x4000000) {
				a_log("BUG_FIXES_DIAG speechExperience %s calls %s", name, where(target).c_str());
			} else {
				std::uintptr_t inner = 0;
				std::memcpy(&inner, reinterpret_cast<const void*>(target + 12), sizeof(inner));
				a_log("BUG_FIXES_DIAG speechExperience %s code=%s[%s]%s", name, hex(target, 12).c_str(), where(inner).c_str(), hex(target + 20, 21).c_str());
			}
		}
	}
}
