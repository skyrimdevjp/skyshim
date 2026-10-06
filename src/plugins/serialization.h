#pragma once
#include <cstdint>
#include <string>

// SKSE プラグインの「セーブへの保存」(co-save)。セーブごとに、同じ名前で拡張子が .skse のファイルを作り、
// プラグインが登録した関数に、保存・読み込み・初期化の機会を渡す。ファイルの形式と手順は SKSE64 の Serialization と同じ
// (SKSE64 が作った .skse を読め、Skyshim が作った .skse を SKSE64 が読める)。
namespace skyshim::plugins::serialization
{
	using LogFn = void (*)(const char*, ...);

	// a_skseVersion と a_runtimeVersion は、ファイルの先頭に書く値(プラグインに知らせる版と同じ)。
	void Init(LogFn a_log, std::uint32_t a_skseVersion, std::uint32_t a_runtimeVersion);

	// プラグインに渡す SKSESerializationInterface。
	void* Interface();

	// 保存の関数を登録したプラグインが、1 つでもあるか(無ければ、.skse を作らない)。
	bool AnyPlugin();

	// これから保存・読み込みするセーブの名前(拡張子 .ess は、付いていても、いなくてもよい)。空文字列で取り消す。
	void SetSaveName(const std::string& a_name);

	void Save();    // .skse を作り、各プラグインの保存の関数を呼ぶ
	void Load();    // .skse を読み、各プラグインの読み込みの関数を呼ぶ
	void Revert();  // 各プラグインの初期化の関数を呼ぶ(ロードの前、ニューゲームの前)

	// このハンドルのプラグインが登録した関数を取り消す(SKSEPlugin_Load が失敗したとき)。
	void Forget(std::uint32_t a_plugin);

	// セーブ(.ess)が消えていたら、同じ名前の .skse も消す。
	void DeleteSave(const std::string& a_name);
}
