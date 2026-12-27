#pragma once
// SSE Display Tweaks(SlavicPotato、MIT)の内蔵版。D1: 設定、イベント、描画、ウィンドウ、D2: Havok、操作、そのほか、Papyrus(docs/DISPLAY_TWEAKS_SPS_PLAN.md の 5 章)。SE 1.5.97 だけ。
// OSD(D3)がまだ無く、実機での確認も残っているので、既定は off。
#include <cstdint>

namespace skyshim::displaytweaks
{
	using LogFn = void (*)(const char*, ...);

	enum class Result
	{
		kOff,        // 入れていない。ゲームのコードは元のまま。外部の SSEDisplayTweaks.dll を読み込んでよい
		kActive,     // 入れた。外部の DLL を読み込んではいけない
		kCorrupted,  // 元に戻せない。続けてはいけない
	};

	// プラグインの読み込みより前に、メインスレッドで 1 回だけ呼ぶ。カレントフォルダは、ゲームのフォルダ。
	Result Install(LogFn a_log);
	// SKSE のメッセージ(plugins::Message)。
	void OnMessage(std::uint32_t a_type);
}
