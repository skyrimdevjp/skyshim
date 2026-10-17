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

	// Skyshim 自身のデータ(Papyrus のイベントの登録など)を、SKSE 本体の領域(識別番号 0)に保存する受け口。SKSE64 の Core_* と同じ役目。
	struct CoreData
	{
		bool (*hasData)() = nullptr;                                                         // 保存するものがあるか(無く、プラグインも無ければ .skse を作らない)
		void (*revert)() = nullptr;                                                          // ロード・ニューゲームの前に消す
		void (*save)() = nullptr;                                                            // WriteRecord で書く
		void (*load)(std::uint32_t a_type, std::uint32_t a_version, std::uint32_t a_length) = nullptr;  // 知らない種類の記録ごとに呼ぶ(SKSE64 が書いた MENR などの記録も)。ReadRecordData で読む
		const char* (*loadSummary)() = nullptr;                                              // 領域を読み終えたあとに呼ぶ。null でなければ、ログに書く
	};
	void SetCoreData(const CoreData& a_core);
	bool WriteCoreRecord(std::uint32_t a_type, std::uint32_t a_version, const void* a_buf, std::uint32_t a_length);  // save の中で使う
	std::uint32_t ReadCoreData(void* a_buf, std::uint32_t a_length);                                             // load の中で使う
	bool ResolveSavedHandle(std::uint64_t a_handle, std::uint64_t* a_out);                                       // 保存したハンドルを、今のロード順に直す

	// セーブ(.ess)が消えていたら、同じ名前の .skse も消す。
	void DeleteSave(const std::string& a_name);
}
