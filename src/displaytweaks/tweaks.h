#pragma once
// D2: Havok、操作、そのほか、Papyrus(SSE Display Tweaks 0.5.12 の havok.cpp、controls.cpp、misc.cpp、papyrus.cpp の移植)。1.5.97 だけ。
// 休止(displaytweaks.cpp)とは独立に動く。どの修正も、実際のフレームの時間から計算するので、表示をゲームの元の動作に戻しても正しく働く。
#include "hooks/patchset.h"
#include "settings.h"

#include <dxgi.h>

#include <cstddef>

namespace skyshim::displaytweaks::tweaks
{
	using LogFn = void (*)(const char*, ...);

	void AddPatches(hooks::PatchSet& a_patches, const Settings& a_settings, LogFn a_log);
	// ゲームが ini を読み終えたところ。
	void OnGameSettingsLoaded();
	// 画面を作る直前。a_desc は、ゲームが渡した値。
	void OnCreateScreen(const DXGI_SWAP_CHAIN_DESC& a_desc);
	void OnDataLoaded();
	// 表示が休止に入った。
	//   固定した物理の時間(DynamicMaxTimeScaling=false): フレーム制限を前提にした値なので、時間も回数も、ゲームの元の値に戻す。割り込みは無い。
	//   動的な物理の時間: 割り込みは残り、実際のフレームの時間から計算を続ける。回数(3 と 1。PerformanceMode なら 1 と 1)は、この計算と組なので戻さない。
	void OnPassive();
	// OSD の行(osd.h の LineFn)。使わない行には nullptr を返す。順は、物理、Papyrus の割り当て、VM の過負荷。
	using LineFn = void (*)(wchar_t*, std::size_t);
	LineFn OsdLine(int a_index);
	// 試験用。今の物理の時間と、Papyrus の割り当てをログに書く。
	void LogState();
}
