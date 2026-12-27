// SSE Display Tweaks 0.5.12(SlavicPotato、MIT。同じフォルダの LICENSE)の havok.cpp、controls.cpp、misc.cpp、papyrus.cpp の移植。
// 移植元: https://github.com/SlavicPotato/SSEDisplayTweaks のコミット 41668a7(原本は third_party\SSEDisplayTweaks-MIT)。
// 主な変更:
//   - 割り込みは hooks::PatchSet で入れる。中継コードは stubs.cpp。
//   - 設定が見つからないとき、元はゲームを止める。こちらは、その機能だけゲームの既定の値で動かし、ログに書く。
//   - 座ったときの視点は、式の途中で打ち消し合う感度の設定(fMouseHeading*)を掛けない(結果は同じ。感度 0 のときに NaN にならない)。
//   - 物理の時間は、自分のフレームの時間が読めない値のとき、最も短い時間を使う(havok.h)。
//   - 視点の上下感度とスロー中のカメラは、1.5.97 では元も何もしない。上下感度は、内蔵の Engine Fixes が直す。
//   - OSD の値は、更新の時点の値を出す(元は、前の更新からの平均)。
#include "havok.h"
#include "stubs.h"

#include "RE/Skyrim.h"
#include "REL/Relocation.h"

#include <Windows.h>

#include "tweaks.h"  // Windows.h を使う(CommonLib の後に置く)

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cwchar>
#include <limits>

#if !defined(SKYRIM_SUPPORT_AE)  // 場所と命令は 1.5.97 のもの
namespace skyshim::displaytweaks::tweaks
{
	namespace
	{
		constexpr float kEpsilon = std::numeric_limits<float>::epsilon();

		LogFn    g_log = nullptr;
		Settings g_settings;

		// 1 フレームの時間(秒)。実時間(523661)と、ゲームの時間の速さを掛けたもの(523660)。
		const float* g_time = nullptr;
		const float* g_gameTime = nullptr;

		// ゲームの設定の場所。見つかるまでは、ゲームの既定の値を指す(中継コードは、いつ動いても読める)。
		float  g_defaults[] = { 0.02f, 0.01f, 10.0f, 2.0f, 25.0f, 1.2f };
		float* g_mapSpeed = &g_defaults[0];
		float* g_vanityIncrement = &g_defaults[1];
		float* g_dialogueSpeed = &g_defaults[2];
		float* g_freeCameraRun = &g_defaults[3];
		float* g_dialogueStart = &g_defaults[4];
		float* g_budgetMs = &g_defaults[5];

		// 物理
		using PhysicsTime_t = void (*)(float, bool, std::uint8_t);
		std::uintptr_t g_physicsTime = 0;
		havok::Range   g_range;
		float*         g_maxTime = nullptr;
		float*         g_maxTimeComplex = nullptr;
		RE::Setting*   g_steps = nullptr;
		RE::Setting*   g_stepsComplex = nullptr;
		float          g_oldMaxTime = 0.0f, g_oldMaxTimeComplex = 0.0f;
		std::int32_t   g_oldSteps = 0, g_oldStepsComplex = 0;
		bool           g_complex = false;  // 最後の計算で、複雑な場面の値を使った(OSD に出す)
		bool           g_fixedTime = false;  // 起動のときに 1 回だけ決めた(DynamicMaxTimeScaling=false)
		// 表示が休止した。こちらのフレーム制限が無くなるので、最大 FPS の見込みは使えない。
		std::atomic<bool> g_passive{ false };

		std::uintptr_t  g_addMapPosition = 0, g_dialogueInput = 0;
		havok::Budget   g_budget;
		std::atomic<std::uint32_t> g_screensKept{ 0 }, g_screensSkipped{ 0 };

		// ---- 物理 ----

		void PhysicsTimeHook(float a_time, bool a_complex, std::uint8_t a_unk)
		{
			g_complex = a_complex;
			if (g_maxTime) {
				auto range = g_range;
				if (g_passive.load(std::memory_order_relaxed)) range.shortest = (std::min)(range.shortest, 1.0f / 240.0f);
				const auto t = havok::Calculate(*g_time, range);
				*g_maxTime = t.maxTime;
				if (a_complex) *g_maxTimeComplex = t.maxTimeComplex;
			}
			reinterpret_cast<PhysicsTime_t>(g_physicsTime)(a_time, a_complex, a_unk);
		}

		void SetSteps(RE::Setting* a_setting, std::int32_t a_value, bool a_adjust, const char* a_name)
		{
			auto& v = a_setting->data.i;
			if (v == a_value) return;
			if (v == 0 || a_adjust) {
				g_log("DISPLAY_TWEAKS %s %d -> %d", a_name, v, a_value);
				v = a_value;
			} else {
				g_log("DISPLAY_TWEAKS warning: %s is %d (recommended %d)", a_name, v, a_value);
			}
		}

		// ---- 操作 ----

		// a_controls +0x2C は、視点の左右の入力。a_state +0x68 は、座ったときの向き(どちらも 49805 の命令で確かめた)。
		void SittingLook(const std::byte* a_controls, std::byte* a_state)
		{
			const float time = *g_time;
			if (!(time >= kEpsilon)) return;
			static const auto* const speed = reinterpret_cast<const float*>(REL::ID(509776).address());
			// 元の式は speed * (x / (f / time) * (f * 30))。f は打ち消し合う。
			*reinterpret_cast<float*>(a_state + 0x68) += *speed * (*reinterpret_cast<const float*>(a_controls + 0x2C) * time * 30.0f);
		}

		// 32285: a_camera +0x10(MIT 版 CommonLib の TESCamera::translationInput)へ足す関数。
		void AddMapPosition(std::byte* a_camera, float a_x, float a_y, float a_z)
		{
			reinterpret_cast<void (*)(std::byte*, float, float, float)>(g_addMapPosition)(a_camera, a_x, a_y, a_z);
			auto* const p = reinterpret_cast<float*>(a_camera + 0x10);
			const float length = p[0] * p[0] + p[1] * p[1];
			if (length >= kEpsilon * kEpsilon) {
				const float s = 1.0f / std::sqrt(length);
				p[0] *= std::fabs(p[0]) * s;
				p[1] *= std::fabs(p[1]) * s;
			}
		}

		float Ramp(float a_value, float a_low, float a_high)
		{
			return a_high > a_low ? std::clamp((a_value - a_low) / (a_high - a_low), 0.0f, 1.0f) : 0.0f;
		}

		// 会話の間、カーソルが画面の端に近いほど、視点を速く動かす。
		void DialogueEdge(std::byte* a_controls)
		{
			reinterpret_cast<void (*)(std::byte*)>(g_dialogueInput)(a_controls);
			const float start = *g_dialogueStart;
			const auto* c = RE::MenuCursor::GetSingleton();
			if (!(start > 0.0f) || !c) return;
			const float left = c->safeZoneX, top = c->safeZoneY, right = c->screenWidthX, bottom = c->screenWidthY;
			float       m = -1.0f;
			if (c->cursorPosX > right - start) m = Ramp(c->cursorPosX, right - start, right);
			else if (c->cursorPosX < left + start) m = 1.0f - Ramp(c->cursorPosX, left, left + start);
			if (c->cursorPosY < top + start) m = (std::max)(m, 1.0f - Ramp(c->cursorPosY, top, top + start));
			else if (c->cursorPosY > bottom - start) m = (std::max)(m, Ramp(c->cursorPosY, bottom - start, bottom));
			if (m < 0.0f) return;
			auto* const look = reinterpret_cast<float*>(a_controls + 0x2C);
			look[0] *= m * m;
			look[1] *= m * m;
		}

		// ---- そのほか ----

		// a_collection +0x8 は ini のパス。仮想関数 9 は、全部の項目を読む(MIT 版 CommonLib の SettingCollection)。
		void LoadIniIfPresent(void* a_collection)
		{
			const auto attributes = GetFileAttributesA(static_cast<const char*>(a_collection) + 8);
			if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return;
			(*static_cast<void (***)(void*)>(a_collection))[9](a_collection);
		}

		bool Contains(const std::vector<std::string>& a_names, const char* a_name)
		{
			return std::any_of(a_names.begin(), a_names.end(), [&](const std::string& n) { return _stricmp(n.c_str(), a_name) == 0; });
		}

		bool KeepLoadScreen(const RE::TESForm* a_form)
		{
			const auto& s = g_settings.misc;
			bool        keep = true;
			if (s.blockAll && s.allow.empty()) {
				keep = false;
			} else if (auto* const data = RE::TESDataHandler::GetSingleton()) {
				const auto  id = a_form->GetFormID();
				const auto* file = id >> 24 == 0xFE ? data->LookupLoadedLightModByIndex(static_cast<std::uint16_t>((id >> 12) & 0xFFF)) : data->LookupLoadedModByIndex(static_cast<std::uint8_t>(id >> 24));
				if (file) keep = Contains(s.allow, file->fileName) || !(s.blockAll || Contains(s.block, file->fileName));
			}
			++(keep ? g_screensKept : g_screensSkipped);
			return keep;
		}

		// ---- Papyrus ----

		float UpdateBudget()
		{
			const float ms = g_budget.Next(*g_time);
			*g_budgetMs = ms;
			return ms;
		}

		// ---- 元の命令(1.5.97 の実行ファイルで確かめた) ----

		constexpr std::uint8_t kPhysicsDamage[] = { 0xF3, 0x0F, 0x59, 0xC2, 0xC3 };                        // mulss xmm0,xmm2 / ret
		constexpr std::uint8_t kThreshold[] = { 0xC7, 0x44, 0x24, 0x30, 0xFF, 0xFF, 0x7F, 0x7F };          // mov [rsp+30h],FLT_MAX
		constexpr std::uint8_t kSitting[] = { 0xF3, 0x0F, 0x10, 0x05, 0xAB, 0xB1, 0x5A, 0x01, 0xF3, 0x0F, 0x59, 0x40, 0x2C, 0xF3, 0x0F, 0x58, 0x43, 0x68, 0xF3, 0x0F, 0x11, 0x43, 0x68 };
		constexpr std::uint8_t kMapUp[] = { 0xF3, 0x0F, 0x10, 0x15, 0xC1, 0x40, 0x51, 0x01 };              // movss xmm2,[fMapMoveKeyboardSpeed]
		constexpr std::uint8_t kMapDown[] = { 0xF3, 0x0F, 0x10, 0x15, 0x95, 0x40, 0x51, 0x01 };
		constexpr std::uint8_t kMapLeft[] = { 0xF3, 0x0F, 0x10, 0x0D, 0x65, 0x40, 0x51, 0x01 };            // movss xmm1,[...]
		constexpr std::uint8_t kMapRight[] = { 0xF3, 0x0F, 0x10, 0x0D, 0x38, 0x40, 0x51, 0x01 };
		constexpr std::uint8_t kVanity[] = { 0xF3, 0x0F, 0x5C, 0x05, 0xBE, 0xC8, 0x5A, 0x01 };             // subss xmm0,[fAutoVanityIncrement]
		constexpr std::uint8_t kDialogue[] = { 0xF3, 0x0F, 0x10, 0x0D, 0x54, 0xCC, 0x6E, 0x01 };           // movss xmm1,[fPCDialogueLookSpeed]
		constexpr std::uint8_t kDialogueEdge[] = { 0xF3, 0x0F, 0x11, 0x43, 0x2C, 0x48, 0x8B, 0xCB, 0xE8, 0x3D, 0x21, 0x00, 0x00 };
		constexpr std::uint8_t kGamepadCursor[] = { 0xF3, 0x0F, 0x59, 0x61, 0x1C };                        // mulss xmm4,[rcx+1Ch]
		constexpr std::uint8_t kLockpick[] = { 0xF3, 0x0F, 0x59, 0x0D, 0x02, 0x52, 0x6D, 0x02 };           // mulss xmm1,[フレームの時間]
		constexpr std::uint8_t kFreeCameraForward[] = { 0xF3, 0x44, 0x0F, 0x10, 0x50, 0x24 };              // movss xmm10,[rax+24h]
		constexpr std::uint8_t kFreeCameraVertical[] = { 0xF3, 0x0F, 0x59, 0xC1, 0xF3, 0x0F, 0x59, 0xD1 }; // mulss xmm0,xmm1 / mulss xmm2,xmm1
		constexpr std::uint8_t kFreeCameraUp[] = { 0x0F, 0x28, 0xD8, 0x74, 0x08 };                         // movaps xmm3,xmm0 / je +8
		constexpr std::uint8_t kLoadIni[] = { 0x49, 0x8B, 0x06, 0x49, 0x8B, 0xCE, 0xFF, 0x50, 0x48 };      // mov rax,[r14] / mov rcx,r14 / call [rax+48h]
		constexpr std::uint8_t kLoadScreen[] = { 0x48, 0x8B, 0xCD, 0xE8, 0xC2, 0x8D, 0xE9, 0xFF };         // mov rcx,rbp / call 13902
		constexpr std::uint8_t kExpression[] = { 0x41, 0xFF }, kExpressionNew[] = { 0x01, 0x90 };          // lea eax,[r9-1] → lea eax,[r9]
		constexpr std::uint8_t kExpressionMax[] = { 0x0F }, kExpressionMaxNew[] = { 0x10 };                // cmp eax,0Fh → 10h
		constexpr std::uint8_t kActorFade1[] = { 0x48, 0x8B }, kActorFade1New[] = { 0xEB, 0x69 };          // → jmp +69h
		constexpr std::uint8_t kActorFade2[] = { 0x4C, 0x8B }, kActorFade2New[] = { 0xEB, 0x60 };          // → jmp +60h
		constexpr std::uint8_t kPlayerFade[] = { 0xF3, 0x0F }, kPlayerFadeNew[] = { 0xEB, 0x58 };          // → jmp +58h
		constexpr std::uint8_t kBudgetGame[] = { 0xF3, 0x0F, 0x10, 0x35, 0xD8, 0x2F, 0x4D, 0x01 };         // movss xmm6,[fUpdateBudgetMS]
		constexpr std::uint8_t kBudgetUi[] = { 0xF3, 0x0F, 0x10, 0x35, 0xF8, 0x2E, 0x4D, 0x01 };

		template <class Collection>
		void Bind(float*& a_out, const char* a_name)
		{
			auto* const ini = Collection::GetSingleton();
			auto* const setting = ini ? ini->GetSetting(a_name) : nullptr;
			if (setting && setting->GetType() == RE::Setting::Type::kFloat) a_out = &setting->data.f;
			else g_log("DISPLAY_TWEAKS warning: %s not found; the game's default value is used", a_name);
		}
	}

	void AddPatches(hooks::PatchSet& a_patches, const Settings& a_settings, LogFn a_log)
	{
		g_log = a_log;
		g_settings = a_settings;
		g_time = reinterpret_cast<const float*>(REL::ID(523661).address());
		g_gameTime = reinterpret_cast<const float*>(REL::ID(523660).address());
		const auto at = [](std::uint64_t a_id, std::size_t a_offset = 0) { return REL::ID(a_id).address() + a_offset; };
		const auto stub = [&](const char* a_label, std::uintptr_t a_site, const auto& a_expected, const stubs::Code& a_code) {
			a_patches.AddStub(a_label, a_site, a_expected, sizeof(a_expected), a_code.bytes, a_code.size);
		};

		const auto& h = a_settings.havok;
		if (h.enabled) {
			if (h.dynamic && h.minFps != h.maxFps) a_patches.AddCall("physics time", at(35574, 0x9F), at(76017), &PhysicsTimeHook, &g_physicsTime);
			if (h.damagePatch) stub("physics damage", at(25478, 0x5F), kPhysicsDamage, stubs::PhysicsDamage(g_gameTime, h.damageMult));
		}

		const auto& c = a_settings.controls;
		if (c.movement) stub("movement threshold", at(40937, 0x300), kThreshold, stubs::MovementThreshold(at(40937, 0x308), c.movementThreshold));
		if (c.sitting) stub("sitting look", at(49805, 0xAD), kSitting, stubs::SittingLook(at(49805, 0xC4), reinterpret_cast<const void*>(&SittingLook)));
		if (c.map) {
			stub("map up", at(52170, 0xB7), kMapUp, stubs::MapMove(at(52170, 0xBF), &g_mapSpeed, g_time, c.mapSpeed, true));
			stub("map down", at(52170, 0xE3), kMapDown, stubs::MapMove(at(52170, 0xEB), &g_mapSpeed, g_time, c.mapSpeed, true));
			stub("map left", at(52170, 0x113), kMapLeft, stubs::MapMove(at(52170, 0x11B), &g_mapSpeed, g_time, c.mapSpeed, false));
			stub("map right", at(52170, 0x140), kMapRight, stubs::MapMove(at(52170, 0x148), &g_mapSpeed, g_time, c.mapSpeed, false));
			a_patches.AddCall("map position", at(52170, 0x155), at(32285), reinterpret_cast<const void*>(&AddMapPosition), &g_addMapPosition);
		}
		if (c.vanityCamera) stub("vanity camera", at(49781, 0xE2), kVanity, stubs::VanityCamera(at(49781, 0xEA), &g_vanityIncrement, g_gameTime));
		if (c.dialogue) stub("dialogue look", at(41259, 0x1CC), kDialogue, stubs::DialogueLook(at(41259, 0x1D4), &g_dialogueSpeed, g_time));
		if (c.dialogueEdge) {
			g_dialogueInput = at(41292);
			stub("dialogue edge", at(41259, 0x1E6), kDialogueEdge, stubs::DialogueEdge(at(41259, 0x1F3), reinterpret_cast<const void*>(&DialogueEdge)));
		}
		if (c.gamepadCursor) stub("gamepad cursor", at(80428, 0x4A), kGamepadCursor, stubs::GamepadCursor(at(80428, 0x4F), g_time));
		if (c.lockpick) stub("lockpick", at(51076, 0x42), kLockpick, stubs::Lockpick(at(51076, 0x4A)));
		if (c.freeCameraVertical) stub("free camera look", at(49819, 0x97), kFreeCameraVertical, stubs::FreeCameraVertical(at(49819, 0x9F)));
		if (c.freeCameraMove) {
			stub("free camera forward", at(49819, 0x74), kFreeCameraForward, stubs::FreeCameraForward(at(49819, 0x7A)));
			// 戻り先は、走る速さを掛ける命令。走っていなくても 1 回、走っていれば 2 回掛かるが、0.5.12 も 0.5.25 もこうなっている。配布の ini では off。
			stub("free camera up", at(49819, 0x285), kFreeCameraUp, stubs::FreeCameraUp(at(49819, 0x28A), &g_freeCameraRun, g_time));
		}
		if (c.verticalLook || c.slowTimeCamera) a_log("DISPLAY_TWEAKS note: VerticalLookSensitivityFix and SlowTimeCameraMovementFix do nothing on 1.5.97 (vertical look belongs to Engine Fixes)");

		const auto& m = a_settings.misc;
		if (m.skipMissingIni) stub("plugin ini", at(35652, 0x153), kLoadIni, stubs::LoadIni(at(35652, 0x15C), reinterpret_cast<const void*>(&LoadIniIfPresent)));
		if (m.loadScreenFilter) stub("load screens", at(21366, 0x36), kLoadScreen, stubs::LoadScreen(at(21366, 0x3E), at(21366, 0x522), reinterpret_cast<const void*>(&KeepLoadScreen), at(13902)));
		if (m.noActorFade) {
			a_patches.AddBytes("actor fade 1", at(32270, 0x4F3), kActorFade1, kActorFade1New, 2);
			a_patches.AddBytes("actor fade 2", at(32270, 0x4FC), kActorFade2, kActorFade2New, 2);
		}
		if (m.noPlayerFade) a_patches.AddBytes("player fade", at(49899, 0x431), kPlayerFade, kPlayerFadeNew, 2);

		const auto& p = a_settings.papyrus;
		if (p.expressionFix) {
			a_patches.AddBytes("expression", at(53926, 0x1A), kExpression, kExpressionNew, 2);
			a_patches.AddBytes("expression range", at(53926, 0x29), kExpressionMax, kExpressionMaxNew, 1);
		}
		if (p.dynamicBudget) {
			if (p.budgetMaxFps <= 60.0f) {
				a_log("DISPLAY_TWEAKS DynamicUpdateBudget=off (BudgetMaxFPS is 60)");
			} else {
				g_budget.Configure(p.budgetBase, p.budgetMaxFps);
				stub("papyrus budget", at(53117, 0x90), kBudgetGame, stubs::UpdateBudget(at(53117, 0x98), reinterpret_cast<const void*>(&UpdateBudget)));
				stub("papyrus budget (menus)", at(53118, 0x90), kBudgetUi, stubs::UpdateBudget(at(53118, 0x98), reinterpret_cast<const void*>(&UpdateBudget)));
				a_log("DISPLAY_TWEAKS papyrus budget: %.6g ms at 60 FPS or less, %.6g ms at %.6g FPS", p.budgetBase, p.budgetBase * 60.0f / p.budgetMaxFps, p.budgetMaxFps);
			}
		}
	}

	void OnGameSettingsLoaded()
	{
		using Ini = RE::INISettingCollection;
		Bind<Ini>(g_mapSpeed, "fMapMoveKeyboardSpeed:MapMenu");
		Bind<Ini>(g_vanityIncrement, "fAutoVanityIncrement:Camera");
		Bind<Ini>(g_dialogueSpeed, "fPCDialogueLookSpeed:Controls");
		Bind<Ini>(g_freeCameraRun, "fFreeCameraRunSpeed:Camera");
		Bind<Ini>(g_dialogueStart, "fPCDialogueLookStart:Controls");
		Bind<Ini>(g_budgetMs, "fUpdateBudgetMS:Papyrus");
		if (!g_settings.havok.enabled) return;
		auto* const ini = Ini::GetSingleton();
		auto* const time = ini ? ini->GetSetting("fMaxTime:HAVOK") : nullptr;
		auto* const complex = ini ? ini->GetSetting("fMaxTimeComplex:HAVOK") : nullptr;
		g_steps = ini ? ini->GetSetting("uMaxNumPhysicsStepsPerUpdate:HAVOK") : nullptr;
		g_stepsComplex = ini ? ini->GetSetting("uMaxNumPhysicsStepsPerUpdateComplex:HAVOK") : nullptr;
		if (!time || !complex || !g_steps || !g_stepsComplex) {
			g_log("DISPLAY_TWEAKS warning: a [HAVOK] setting was not found; the physics settings stay as they are");
			return;
		}
		g_oldMaxTime = time->data.f;
		g_oldMaxTimeComplex = complex->data.f;
		g_oldSteps = g_steps->data.i;
		g_oldStepsComplex = g_stepsComplex->data.i;
		g_maxTimeComplex = &complex->data.f;
		g_maxTime = &time->data.f;
	}

	void OnCreateScreen(const DXGI_SWAP_CHAIN_DESC& a_desc)
	{
		const auto& h = g_settings.havok;
		if (!h.enabled || !g_maxTime) return;
		const auto& rate = a_desc.BufferDesc.RefreshRate;
		const float known = havok::KnownMaxFps(g_settings.vsync && !a_desc.Windowed && rate.Denominator ? static_cast<float>(rate.Numerator / rate.Denominator) : 0.0f, g_settings.gameLimit);
		const auto  automatic = [&](float a_default) {
			if (known > 0.0f) return known;
			g_log("DISPLAY_TWEAKS warning: the highest frame rate is unknown, using %.6g for the physics", a_default);
			return a_default;
		};
		g_range.complexOffset = h.complexOffset;
		g_range.performance = h.performance;
		g_range.longest = 1.0f / h.minFps;
		if (g_physicsTime) {
			g_range.shortest = 1.0f / (h.maxFps > 0.0f ? h.maxFps : automatic(240.0f));
			g_range.longest = (std::max)(g_range.longest, g_range.shortest);
			g_log("DISPLAY_TWEAKS physics (dynamic): fMaxTime %.6g-%.6g, complex offset %.6g, highest FPS %.6g", g_range.shortest, g_range.longest, g_range.complexOffset, 1.0f / g_range.shortest);
		} else if (g_passive.load()) {
			g_log("DISPLAY_TWEAKS physics (static): not applied, the display is passive");
			return;
		} else {
			g_range.shortest = g_range.longest = 1.0f / (h.maxFps > 0.0f ? h.maxFps : automatic(60.0f));
			const auto t = havok::Calculate(g_range.shortest, g_range);
			*g_maxTime = t.maxTime;
			*g_maxTimeComplex = t.maxTimeComplex;
			g_fixedTime = true;
			g_log("DISPLAY_TWEAKS physics (static): fMaxTime %.6g fMaxTimeComplex %.6g, highest FPS %.6g", t.maxTime, t.maxTimeComplex, 1.0f / g_range.shortest);
		}
		if (known > 0.0f && known * g_range.shortest > 1.0f) g_log("DISPLAY_TWEAKS warning: the frame rate can go above the physics limit (MaximumFramerate); physics may misbehave");
		SetSteps(g_steps, h.performance ? 1 : 3, h.performance || g_settings.adjustGameSettings, "uMaxNumPhysicsStepsPerUpdate");
		SetSteps(g_stepsComplex, 1, g_settings.adjustGameSettings, "uMaxNumPhysicsStepsPerUpdateComplex");
	}

	void OnPassive()
	{
		g_passive.store(true);
		if (!g_fixedTime || !g_maxTime) return;
		*g_maxTime = g_oldMaxTime;
		*g_maxTimeComplex = g_oldMaxTimeComplex;
		g_steps->data.i = g_oldSteps;
		g_stepsComplex->data.i = g_oldStepsComplex;
		g_log("DISPLAY_TWEAKS physics: back to the game's values, fMaxTime %.6g fMaxTimeComplex %.6g steps %d/%d", g_oldMaxTime, g_oldMaxTimeComplex, g_oldSteps, g_oldStepsComplex);
	}

	LineFn OsdLine(int a_index)
	{
		const auto& s = g_settings;
		switch (a_index) {
		case 0:
			if (!s.osd.havok || !g_physicsTime || !g_maxTime) return nullptr;
			return [](wchar_t* a_text, std::size_t a_size) { swprintf_s(a_text, a_size, g_complex ? L"fMaxTimeComplex: %.4g" : L"fMaxTime: %.4g", g_complex ? *g_maxTimeComplex : *g_maxTime); };
		case 1:
			if (!s.osd.budget || !s.papyrus.dynamicBudget) return nullptr;
			return [](wchar_t* a_text, std::size_t a_size) { swprintf_s(a_text, a_size, L"fUpdateBudgetMS: %.4g", *g_budgetMs); };
		case 2:
			if (!s.osd.overstressed) return nullptr;
			return [](wchar_t* a_text, std::size_t a_size) {
				const auto* const vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
				if (vm && vm->overstressed) wcscpy_s(a_text, a_size, L"VM Overstressed");
			};
		}
		return nullptr;
	}

	void LogState()
	{
		if (g_maxTime) g_log("DISPLAY_TWEAKS state frame=%.6f fMaxTime=%.6f complex=%.6f steps=%d budget_ms=%.4f", *g_time, *g_maxTime, *g_maxTimeComplex, g_steps->data.i, *g_budgetMs);
	}

	void OnDataLoaded()
	{
		if (g_settings.misc.loadScreenFilter) g_log("DISPLAY_TWEAKS load screens: %u kept, %u skipped", g_screensKept.load(), g_screensSkipped.load());
		auto* const data = g_settings.misc.noLensFlare ? RE::TESDataHandler::GetSingleton() : nullptr;
		if (!data) return;
		std::uint32_t count = 0, all = 0;
		for (auto* const weather : data->GetFormArray<RE::TESWeather>()) {
			++all;
			if (weather && weather->sunGlareLensFlare) { weather->sunGlareLensFlare = nullptr; ++count; }
		}
		g_log("DISPLAY_TWEAKS lens flare removed from %u of %u weathers", count, all);
	}
}
#endif
