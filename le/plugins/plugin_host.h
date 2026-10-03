#pragma once
// SKSE プラグイン(Data\SKSE\Plugins の DLL)の読み込みと、プラグインに渡す機能(Skyrim LE)。
// 構造体の配置と手順の参照元は SKSE 1.7.3 の PluginAPI.h と PluginManager.cpp(docs/PROVENANCE.md)。SE 版は src/plugins/。
#include <cstdint>
#include <string>

namespace skyshim::le::game { class VMClassRegistry; class GFxMovieView; class GFxValue; class TESForm; }

namespace skyshim::le::plugins
{
	// プラグインを読み込む。WinMain の前に、Skyshim の割り込みを設置したあとで 1 回だけ呼ぶ(SKSE と同じ時点)。
	// DLL が 1 つでもあれば、先にメッセージ用の割り込み(データの読み込み、セーブ、ロード、ニューゲーム、セーブの削除)を設置する。
	void LoadAll(void (*a_log)(const char*, ...));

	// kInputLoaded を送る(PlayerControls の構築の直後。SKSE の Hooks_Event.cpp と同じ場所)。
	void NotifyInputLoaded();

	// プラグインが登録した Papyrus の関数を、登録させる(Skyshim の関数の登録の直後に呼ぶ)。
	void OnPapyrusRegister(game::VMClassRegistry* a_registry);

	// SWF ごとに、プラグインが登録した skse.plugins.<名前> を作らせる。
	void OnScaleformInject(game::GFxMovieView* a_view, game::GFxValue& a_plugins);

	// MOD イベントを、プラグインの受け口(SKSE の ModCallbackEvent の送り元)にも流す。
	void NotifyModEvent(const std::string& a_event, const std::string& a_str, float a_num, game::TESForm* a_sender);
}
