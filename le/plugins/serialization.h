#pragma once
// SKSE プラグインの「セーブへの保存」(co-save、Skyrim LE)。SE 版の src/plugins/serialization.h と同じ役目。
// セーブごとに、同じ名前で拡張子が .skse のファイルを作り、プラグインが登録した関数に、保存・読み込み・初期化の機会を渡す。
// ファイルの形式は SKSE 1.7.3 の Serialization と同じ(SKSE が作った .skse を読め、Skyshim が作った .skse を SKSE が読める)。
// 保存・読み込み・初期化の時点も SKSE 1.7.3 と同じ(Papyrus の VM の保存・読み込み・初期化の直後。plugin_host.cpp の割り込み)。
#include <cstdint>
#include <string>

namespace skyshim::le::plugins::serialization
{
	using LogFn = void (*)(const char*, ...);

	// a_skseVersion と a_runtimeVersion は、ファイルの先頭に書く値(プラグインに知らせる版と同じ)。
	void Init(LogFn a_log, std::uint32_t a_skseVersion, std::uint32_t a_runtimeVersion);

	// プラグインに渡す SKSESerializationInterface(SKSE 1.7.3 の PluginAPI.h と同じ配置、版 4)。
	void* Interface();

	// これから保存・読み込みするセーブの名前(拡張子 .ess は、付いていても、いなくてもよい)。空文字列で取り消す。
	void SetSaveName(const std::string& a_name);

	void Save();    // .skse を作り、各プラグインの保存の関数を呼ぶ
	void Load();    // .skse を読み、各プラグインの読み込みの関数を呼ぶ
	void Revert();  // 各プラグインの初期化の関数を呼ぶ(ロードの前、ニューゲームの前)
	void FormDeleted(std::uint64_t a_handle);  // フォームが消えたことを、登録したプラグインに知らせる

	// このハンドルのプラグインが登録した関数を取り消す(SKSEPlugin_Load が失敗したとき)。
	void Forget(std::uint32_t a_plugin);

	// Skyshim 自身のデータ(Papyrus のイベントの登録など)を、SKSE 本体の領域(識別番号 0)に保存する受け口。SKSE の Core_* と同じ役目。
	struct CoreData
	{
		bool (*hasData)() = nullptr;                                                                    // 保存するものがあるか
		void (*revert)() = nullptr;                                                                     // ロード・ニューゲームの前に消す
		void (*save)() = nullptr;                                                                       // WriteCoreRecord で書く
		void (*load)(std::uint32_t a_type, std::uint32_t a_version, std::uint32_t a_length) = nullptr;  // 知らない種類の記録ごとに呼ぶ。ReadCoreData で読む
	};
	void          SetCoreData(const CoreData& a_core);
	bool          WriteCoreRecord(std::uint32_t a_type, std::uint32_t a_version, const void* a_buf, std::uint32_t a_length);  // save の中で使う
	std::uint32_t ReadCoreData(void* a_buf, std::uint32_t a_length);                                             // load の中で使う
	bool          ResolveSavedHandle(std::uint64_t a_handle, std::uint64_t* a_out);                              // 保存したハンドルを、今のロード順に直す

	// セーブ(.ess)が消えていたら、同じ名前の .skse も消す。
	void DeleteSave(const std::string& a_name);
}
