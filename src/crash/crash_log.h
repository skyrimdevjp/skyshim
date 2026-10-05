#pragma once
#include <cstddef>
#include <cstdint>

// クラッシュの記録(SE/AE)。処理されなかった例外が起きたとき、Skyshim のログのフォルダに crash-<日時>.log を書く。
// 内容: 例外の種類と場所、呼び出しの経路、レジスタとスタック(指している先の説明つき)、読み込まれている DLL、
// SKSE プラグイン、ゲームのプラグイン(esp/esm/esl)、環境(OS、CPU、GPU、メモリ)。
// 名前の解決は Windows の dbghelp を使う(DLL と同じフォルダに .pdb があれば、関数名が出る)。Crash Logger SSE と同じ目的だが、別の実装。
namespace skyshim::crash
{
	using LogFn = void (*)(const char*, ...);
	using EmitFn = void (*)(const char* a_line, void* a_ctx);

	// ゲームの中身を知っている側(CommonLib を使う部分)が、埋める関数。
	struct Describers
	{
		// a_object の説明を a_out に書く(フォームなら ID と名前など)。a_rtti はクラス名(例: TESObjectREFR)、a_bases は基底クラスの名前を '/' でつないだもの。
		// 書けたら真。Skyshim の側で、例外は捕まえる。
		bool (*describeObject)(const void* a_object, const char* a_rtti, const char* a_bases, char* a_out, std::size_t a_size) = nullptr;
		// 有効なゲームのプラグイン(esp/esm/esl)を、1 行ずつ a_emit に渡す。
		void (*listGamePlugins)(EmitFn a_emit, void* a_ctx) = nullptr;
		// 読み込んだ SKSE プラグインを、1 行ずつ a_emit に渡す。
		void (*listSksePlugins)(EmitFn a_emit, void* a_ctx) = nullptr;
	};

	// 処理されなかった例外を受ける関数を登録する。a_logDir はクラッシュの記録を置くフォルダ、a_version はゲームの版の文字列。
	void Install(LogFn a_log, const wchar_t* a_logDir, const char* a_version);

	// .pdb を探すフォルダを足す(ゲームの Data\SKSE\Plugins など。Crash Logger と同じ置き場所)。無いフォルダは無視する。
	// ゲーム本体の SkyrimSE.pdb(実行ファイルと同じ GUID で作られたもの)を置くと、記録の経路に関数名が付く。
	void AddSymbolDir(const wchar_t* a_dir);

	// ベクター例外ハンドラー(runtime.cpp の VEH)から、すべての例外について呼ぶ。致命的な種類(アクセス違反など)なら、その場で
	// crash-*.log を書く(x64 では、巻き戻しに失敗したときや、ゲームや他の DLL が SetUnhandledExceptionFilter を上書きしたとき、
	// 上のフィルターまで届かないため)。a_ep は EXCEPTION_POINTERS*。
	void OnFirstChance(void* a_ep);
	void SetDescribers(const Describers& a_describers);

	// 自動の確認用: わざと、読めない場所に書き込んで落ちる。
	void SelfTestCrash();
}
