#pragma once
// D2: Havok、操作、そのほか、Papyrus(SSE Display Tweaks 0.5.12 の havok.cpp、controls.cpp、misc.cpp、papyrus.cpp の移植)。1.5.97 だけ。
// 休止(displaytweaks.cpp)とは独立に動く。どの修正も、実際のフレームの時間から計算するので、表示をゲームの元の動作に戻しても正しく働く。
#include "hooks/patchset.h"
#include "settings.h"

#include <dxgi.h>

namespace skyshim::displaytweaks::tweaks
{
	using LogFn = void (*)(const char*, ...);

	void AddPatches(hooks::PatchSet& a_patches, const Settings& a_settings, LogFn a_log);
	// ゲームが ini を読み終えたところ。
	void OnGameSettingsLoaded();
	// 画面を作る直前。a_desc は、ゲームが渡した値。
	void OnCreateScreen(const DXGI_SWAP_CHAIN_DESC& a_desc);
	void OnDataLoaded();
	// 表示が休止に入った。フレーム制限を前提に固定した物理の時間だけを、元に戻す。
	void OnPassive();
	// 試験用。今の物理の時間と、Papyrus の割り当てをログに書く。
	void LogState();
}
