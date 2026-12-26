#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace RE
{
	class GFxMovieView;
	class GFxValue;
	class TESForm;
	namespace BSScript { class IVirtualMachine; }
}

// SKSE プラグイン(Data\SKSE\Plugins の DLL)の読み込みと、プラグインに渡す機能(SKSE の PluginAPI と同じ配置)。
// 配置の参照元は third_party\CommonLibSSE-NG-MIT\include\SKSE\Impl\Stubs.h、手順の参照元は SKSE の PluginManager。
namespace skyshim::plugins
{
	using LogFn = void (*)(const char*, ...);

	// SKSE がプラグインへ送るメッセージの種類(SKSEMessagingInterface と同じ値)。
	enum Message : std::uint32_t
	{
		kPostLoad = 0,
		kPostPostLoad,
		kPreLoadGame,
		kPostLoadGame,
		kSaveGame,
		kDeleteGame,
		kInputLoaded,
		kNewGame,
		kDataLoaded,
	};

	// プラグインを読み込む。WinMain の前に、メインスレッドで 1 回だけ呼ぶ(SKSE と同じ時点)。
	// a_runtime はゲームの版(SKSE の形式で詰めた値)、a_extraDir は追加で探すフォルダ(空なら使わない)。
	// a_loadDlls が false(noplugins.txt など)のときは、DLL を読み込まず、メッセージとセーブの割り込みだけを設置する。
	void LoadAll(LogFn a_log, const std::filesystem::path& a_gameDir, std::uint32_t a_runtime, const std::filesystem::path& a_extraDir, bool a_loadDlls);

	// 読み込みに成功したプラグインの数。
	std::size_t Count();

	// 読み込みに成功したプラグインを、順に a_fn に渡す(クラッシュの記録などに使う)。
	void ForEachLoaded(void (*a_fn)(const char* a_file, const char* a_name, std::uint32_t a_version, void* a_ctx), void* a_ctx);

	// Skyshim の中の受け口を登録する(取り込んだ Engine Fixes など)。プラグインが 1 つも無くても、メッセージが届く。LoadAll より前に呼ぶ。
	void AddInternalListener(void (*a_fn)(Message));

	// Skyshim に内蔵した SKSE プラグイン(取り込んだ Scrambled Bugs など)を登録する。LoadAll が、DLL のプラグインより先に、
	// DLL と同じ手順(SKSEPlugin_Query → SKSEPlugin_Load、プラグインのハンドル、co-save)で呼ぶ。a_file はログと一覧に出す名前。LoadAll より前に呼ぶ。
	// 1.5.97 用の形(a_query と a_load)だけ。noplugins.txt のときも呼ぶ。
	void AddInternalPlugin(const char* a_file, void* a_query, void* a_load);

	// Skyshim の中の Papyrus の関数の登録(取り込んだ po3 Tweaks など)。プラグインの登録と同じく、VM ができたときに呼ばれる。LoadAll より前に呼ぶ。
	void AddInternalPapyrus(bool (*a_fn)(RE::BSScript::IVirtualMachine*));

	// この名前の DLL を、LoadAll で読み込まない(同じ機能を Skyshim が持っているとき)。a_reason はログに出す。LoadAll より前に呼ぶ。
	void SetSkipped(const wchar_t* a_fileName, const char* a_reason);
	// SetSkipped を取り消す(内蔵の機能を入れられなかったとき)。メモリは確保しない。
	void ClearSkipped(const wchar_t* a_fileName);

	// 自動の確認用: 割り込みと同じ道筋(kDeleteGame → ゲームの削除 → .skse の削除)で、セーブを消す。割り込みが無ければ false。メインスレッドで呼ぶ。
	bool DeleteSaveForTest(const char* a_name);

	// 「SKSE」からのメッセージを、登録ずみのプラグインへ送る。
	void Dispatch(Message a_type, void* a_data, std::uint32_t a_dataLen);

	// メインスレッドの処理が動いている前提で、kInputLoaded と kDataLoaded を送る(それぞれ 1 回だけ)。
	void NotifyInputLoaded();
	void NotifyDataLoaded();

	// プラグインが登録した Papyrus の関数を、VM に登録させる(Skyshim の関数の登録の直後に呼ぶ)。
	void OnPapyrusRegister(RE::BSScript::IVirtualMachine* a_vm);

	// SWF ごとに、プラグインが登録した skse.plugins.<名前> を作らせる。
	void OnScaleformInject(RE::GFxMovieView* a_view, RE::GFxValue& a_plugins);

	// MOD イベントを、プラグインの受け口(SKSE の ModCallbackEvent の送り元)にも流す。
	void NotifyModEvent(const std::string& a_event, const std::string& a_str, float a_num, RE::TESForm* a_sender);
}
