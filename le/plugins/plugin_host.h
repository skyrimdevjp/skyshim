#pragma once
// SKSE プラグイン(Data\SKSE\Plugins の DLL)の読み込みと、プラグインに渡す機能(Skyrim LE)。
// 構造体の配置と手順の参照元は SKSE 1.7.3 の PluginAPI.h と PluginManager.cpp(docs/PROVENANCE.md)。SE 版は src/plugins/。
#include <cstdint>
#include <string>

namespace skyshim::le::game { class VMClassRegistry; class GFxMovieView; class GFxValue; class TESForm; }

namespace skyshim::le::plugins
{
	// プラグインを読み込む。WinMain の前に、Skyshim の割り込みを設置したあとで 1 回だけ呼ぶ(SKSE と同じ時点)。
	// 先に、メッセージ用の割り込み(データの読み込み、セーブ、ロード、ニューゲーム、セーブの削除)と、
	// co-save 用の割り込み(Papyrus のデータの保存・読み込み・初期化、フォームの削除)を設置する。
	// co-save には Skyshim 自身のイベントの登録も入るので、プラグインの DLL が無くても設置する。
	void LoadAll(void (*a_log)(const char*, ...));

	// Skyshim の中の機能が、フォームの削除(Papyrus の後始末の直後)を受け取る。LoadAll の前に登録する。
	using FormDeleteListener = void (*)(std::uint64_t a_handle);
	void AddFormDeleteListener(FormDeleteListener a_listener);

	// Skyshim の中の機能(取り込んだ修正)が、プラグインと同じメッセージを受け取る。LoadAll の前に登録する。
	// 登録があれば、プラグインの DLL が 1 つも無くても、メッセージ用の割り込みを設置する。a_type は SKSE の番号。
	enum : std::uint32_t { kMessage_PreLoadGame = 2, kMessage_PostLoadGame = 3 };
	using InternalListener = void (*)(std::uint32_t a_type, void* a_data);
	void AddInternalListener(InternalListener a_listener);

	// 指定した名前の DLL(例: 取り込んだ修正と同じものの外部の DLL)を読み込まない。LoadAll の前に呼ぶ。
	void SetSkipped(const wchar_t* a_file, const char* a_reason);

	// kInputLoaded を送る(PlayerControls の構築の直後。SKSE の Hooks_Event.cpp と同じ場所)。
	void NotifyInputLoaded();

	// プラグインが登録した Papyrus の関数を、登録させる(Skyshim の関数の登録の直後に呼ぶ)。
	void OnPapyrusRegister(game::VMClassRegistry* a_registry);

	// SWF ごとに、プラグインが登録した skse.plugins.<名前> を作らせる。
	void OnScaleformInject(game::GFxMovieView* a_view, game::GFxValue& a_plugins);

	// 読み込んだプラグインの版(SKSE の PluginInfo の version。名前は大文字と小文字を区別しない)。無ければ -1(Papyrus の SKSE.GetPluginVersion)。
	std::int32_t PluginVersion(const char* a_name);

	// MOD イベントを、プラグインの受け口(SKSE の ModCallbackEvent の送り元)にも流す。
	void NotifyModEvent(const std::string& a_event, const std::string& a_str, float a_num, game::TESForm* a_sender);
}
