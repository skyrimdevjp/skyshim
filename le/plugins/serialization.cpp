// SKSE プラグインの「セーブへの保存」(co-save、Skyrim LE)。
//
// ファイルの形式(SKSE 1.7.3 の Serialization.cpp と同じ。数値はリトルエンディアン):
//   Header        { 'SKSE', 形式の版 = 1, SKSE の版, ゲームの版, プラグインの数 }
//   PluginHeader  { プラグインの識別番号(SetUniqueID の値), チャンクの数, 続くデータの長さ }  × プラグインの数
//     ChunkHeader { 種類, 版, 長さ } + データ                                               × チャンクの数
// 識別番号 0 は SKSE 本体の領域。ここに、読み込まれているプラグイン(esp/esm)の一覧('MODS')を書く(SKSE 1.7.3 の SaveModList と同じ形)。
// ロード順が変わったときに、保存したフォーム ID とハンドルを今の番号に直す(ResolveFormId / ResolveHandle)ために使う。
// LE には軽量プラグイン(esl)が無いので、SE 版の 'PLGN' や 0xFE の扱いは要らない。
#include "serialization.h"

#include "../game/forms.h"
#include "../game/ui.h"

#include <windows.h>
#include <shlobj.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>

namespace skyshim::le::plugins::serialization
{
	using namespace skyshim::le::game;

	namespace
	{
		using PluginHandle = std::uint32_t;

		struct SKSESerializationInterface;
		using EventCallback = void (*)(SKSESerializationInterface*);
		using FormDeleteCallback = void (*)(std::uint64_t);

		// SKSE 1.7.3 の PluginAPI.h と同じ配置(版 4)。
		struct SKSESerializationInterface
		{
			std::uint32_t version;
			void          (*SetUniqueID)(PluginHandle, std::uint32_t);
			void          (*SetRevertCallback)(PluginHandle, EventCallback);
			void          (*SetSaveCallback)(PluginHandle, EventCallback);
			void          (*SetLoadCallback)(PluginHandle, EventCallback);
			void          (*SetFormDeleteCallback)(PluginHandle, FormDeleteCallback);
			bool          (*WriteRecord)(std::uint32_t, std::uint32_t, const void*, std::uint32_t);
			bool          (*OpenRecord)(std::uint32_t, std::uint32_t);
			bool          (*WriteRecordData)(const void*, std::uint32_t);
			bool          (*GetNextRecordInfo)(std::uint32_t*, std::uint32_t*, std::uint32_t*);
			std::uint32_t (*ReadRecordData)(void*, std::uint32_t);
			bool          (*ResolveHandle)(std::uint64_t, std::uint64_t*);
			bool          (*ResolveFormId)(std::uint32_t, std::uint32_t*);
		};

		struct Header
		{
			std::uint32_t signature;
			std::uint32_t formatVersion;
			std::uint32_t skseVersion;
			std::uint32_t runtimeVersion;
			std::uint32_t numPlugins;
		};

		struct PluginHeader
		{
			std::uint32_t signature;
			std::uint32_t numChunks;
			std::uint32_t length;
		};

		struct ChunkHeader
		{
			std::uint32_t type;
			std::uint32_t version;
			std::uint32_t length;
		};

		constexpr std::uint32_t kSignature = 0x45534B53;  // ファイルの中で 'S' 'K' 'S' 'E' の順
		constexpr std::uint32_t kFormatVersion = 1;
		constexpr std::uint32_t kChunk_MODS = 0x4D4F4453;  // 'MODS': 読み込まれているプラグインの一覧(個数 1 バイト、名前の長さ 2 バイト + 名前)

		struct PluginCallbacks
		{
			std::uint32_t      uid = 0;
			bool               hadUID = false;
			bool               hadData = false;
			EventCallback      revert = nullptr;
			EventCallback      save = nullptr;
			EventCallback      load = nullptr;
			FormDeleteCallback formDelete = nullptr;
		};

		LogFn         g_log = nullptr;
		std::uint32_t g_skseVersion = 0, g_runtimeVersion = 0;

		std::vector<PluginCallbacks> g_plugins;   // 添字 = プラグインのハンドル
		std::filesystem::path        g_savePath;  // いまのセーブの .skse のパス(空なら未設定)
		std::FILE*                   g_file = nullptr;
		PluginHeader                 g_pluginHeader{};
		std::int64_t                 g_pluginHeaderOffset = 0;
		bool                         g_chunkOpen = false;
		ChunkHeader                  g_chunkHeader{};
		std::int64_t                 g_chunkHeaderOffset = 0;

		// 保存したときのプラグインの番号 → 今の番号(0xFF は、今は読み込まれていない)。
		std::uint8_t g_savedModIndexMap[0x100]{};
		std::uint32_t g_savedModCount = 0;

		void Log(const char* a_fmt, auto... a_args)
		{
			if (g_log) g_log(a_fmt, a_args...);
		}

		PluginCallbacks& Info(PluginHandle a_plugin)
		{
			if (a_plugin >= g_plugins.size()) g_plugins.resize(static_cast<std::size_t>(a_plugin) + 1);
			return g_plugins[a_plugin];
		}

		// ---- 読み込まれているプラグイン(DataHandler 0x012E2CB8 の +0x694 ModList。SKSE 1.7.3 の GameData.h)----
		// ModList: +0x00 tList<ModInfo>(すべてのプラグイン)、+0x08 loadedModCount、+0x0C loadedMods[0xFF](番号の順)。
		// ModInfo: +0x20 名前、+0x40C 番号(読み込まれていなければ 0xFF)。
		std::uint8_t* DataHandlerPtr() { return *reinterpret_cast<std::uint8_t**>(0x012E2CB8); }

		// 今の番号(読み込まれていなければ 0xFF)。
		std::uint8_t CurrentIndexOf(const char* a_name)
		{
			auto* dh = DataHandlerPtr();
			if (!dh) return 0xFF;
			const auto  count = ReadAt<std::uint32_t>(dh, 0x694 + 0x08);
			auto* const* mods = reinterpret_cast<void* const*>(dh + 0x694 + 0x0C);
			for (std::uint32_t i = 0; i < count && i < 0xFF; ++i)
				if (mods[i] && _stricmp(ModInfo::Name(mods[i]), a_name) == 0) return static_cast<std::uint8_t>(i);
			return 0xFF;
		}

		// セーブのフォルダ: <Documents>\My Games\Skyrim\ + INI の sLocalSavePath(既定は Saves\)。SKSE 1.7.3 の MakeSavePath と同じ。
		std::filesystem::path SaveDir()
		{
			wchar_t docs[MAX_PATH]{};
			std::filesystem::path dir;
			if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, SHGFP_TYPE_CURRENT, docs))) dir = std::filesystem::path(docs) / L"My Games" / L"Skyrim";
			std::string local = "Saves\\";
			if (auto* s = GetINISetting("sLocalSavePath:General"); s && s->GetType() == Setting::kType_String && s->data.s) local = s->data.s;
			return dir / local;
		}

		std::string StripEss(const std::string& a_name)
		{
			if (a_name.size() >= 4 && _stricmp(a_name.c_str() + a_name.size() - 4, ".ess") == 0) return a_name.substr(0, a_name.size() - 4);
			return a_name;
		}

		std::int64_t Tell() { return _ftelli64(g_file); }
		void         Seek(std::int64_t a_offset) { _fseeki64(g_file, a_offset, SEEK_SET); }

		// ---- プラグインに渡す関数 ----
		void SetUniqueID(PluginHandle a_plugin, std::uint32_t a_uid)
		{
			for (std::size_t i = 0; i < g_plugins.size(); ++i)
				if (g_plugins[i].hadUID && g_plugins[i].uid == a_uid && i != a_plugin) Log("PLUGIN_COSAVE uid %08X is used by two plugins (handles %u and %u)", a_uid, static_cast<unsigned>(i), a_plugin);
			auto& info = Info(a_plugin);
			info.uid = a_uid;
			info.hadUID = true;
		}

		void SetRevertCallback(PluginHandle a_plugin, EventCallback a_callback) { Info(a_plugin).revert = a_callback; }
		void SetSaveCallback(PluginHandle a_plugin, EventCallback a_callback) { Info(a_plugin).save = a_callback; }
		void SetLoadCallback(PluginHandle a_plugin, EventCallback a_callback) { Info(a_plugin).load = a_callback; }
		void SetFormDeleteCallback(PluginHandle a_plugin, FormDeleteCallback a_callback) { Info(a_plugin).formDelete = a_callback; }

		// 書きかけのチャンクの長さを確定して、ヘッダーを書き戻す。
		void FlushWriteChunk()
		{
			if (!g_chunkOpen) return;
			const std::int64_t cur = Tell();
			g_chunkHeader.length = static_cast<std::uint32_t>(cur - g_chunkHeaderOffset - static_cast<std::int64_t>(sizeof(ChunkHeader)));
			Seek(g_chunkHeaderOffset);
			std::fwrite(&g_chunkHeader, sizeof(g_chunkHeader), 1, g_file);
			Seek(cur);
			g_pluginHeader.length += g_chunkHeader.length + static_cast<std::uint32_t>(sizeof(ChunkHeader));
			g_chunkOpen = false;
		}

		bool OpenRecord(std::uint32_t a_type, std::uint32_t a_version)
		{
			if (!g_file) return false;
			if (!g_pluginHeader.numChunks) {
				// そのプラグインの最初のチャンク: プラグインのヘッダーの場所を空けておく(あとで書き戻す)。
				g_pluginHeaderOffset = Tell();
				const PluginHeader blank{};
				std::fwrite(&blank, sizeof(blank), 1, g_file);
			}
			FlushWriteChunk();
			g_chunkHeaderOffset = Tell();
			const ChunkHeader blank{};
			std::fwrite(&blank, sizeof(blank), 1, g_file);
			++g_pluginHeader.numChunks;
			g_chunkHeader = { a_type, a_version, 0 };
			g_chunkOpen = true;
			return true;
		}

		bool WriteRecordData(const void* a_buf, std::uint32_t a_length)
		{
			if (!g_file || !g_chunkOpen) return false;
			return a_length == 0 || std::fwrite(a_buf, 1, a_length, g_file) == a_length;
		}

		bool WriteRecord(std::uint32_t a_type, std::uint32_t a_version, const void* a_buf, std::uint32_t a_length)
		{
			return OpenRecord(a_type, a_version) && WriteRecordData(a_buf, a_length);
		}

		// 読み残したチャンクのデータを飛ばす。
		void FlushReadRecord()
		{
			if (!g_chunkOpen) return;
			if (g_chunkHeader.length) _fseeki64(g_file, g_chunkHeader.length, SEEK_CUR);
			g_chunkOpen = false;
		}

		bool GetNextRecordInfo(std::uint32_t* a_type, std::uint32_t* a_version, std::uint32_t* a_length)
		{
			if (!g_file) return false;
			FlushReadRecord();
			if (!g_pluginHeader.numChunks) return false;
			--g_pluginHeader.numChunks;
			if (std::fread(&g_chunkHeader, sizeof(g_chunkHeader), 1, g_file) != 1) return false;
			*a_type = g_chunkHeader.type;
			*a_version = g_chunkHeader.version;
			*a_length = g_chunkHeader.length;
			g_chunkOpen = true;
			return true;
		}

		std::uint32_t ReadRecordData(void* a_buf, std::uint32_t a_length)
		{
			if (!g_file || !g_chunkOpen) return 0;
			if (a_length > g_chunkHeader.length) a_length = g_chunkHeader.length;
			const auto read = static_cast<std::uint32_t>(std::fread(a_buf, 1, a_length, g_file));
			g_chunkHeader.length -= read;
			return read;
		}

		std::uint8_t ResolveModIndex(std::uint32_t a_saved) { return a_saved < g_savedModCount ? g_savedModIndexMap[a_saved] : 0xFF; }

		bool ResolveFormId(std::uint32_t a_formId, std::uint32_t* a_out)
		{
			const std::uint32_t mod = a_formId >> 24;
			if (mod == 0xFF) { *a_out = a_formId; return true; }  // その場で作られたフォーム
			const std::uint32_t loaded = ResolveModIndex(mod);
			if (loaded == 0xFF) return false;
			*a_out = (a_formId & 0x00FFFFFF) | (loaded << 24);
			return true;
		}

		bool ResolveHandle(std::uint64_t a_handle, std::uint64_t* a_out)
		{
			const auto mod = static_cast<std::uint32_t>((a_handle >> 24) & 0xFF);
			if (mod == 0xFF) { *a_out = a_handle; return true; }
			const std::uint64_t loaded = ResolveModIndex(mod);
			if (loaded == 0xFF) return false;
			*a_out = (a_handle & 0xFFFFFFFF00FFFFFFull) | (loaded << 24);
			return true;
		}

		CoreData g_core;  // Skyshim 自身のデータ(events.cpp が設定する)

		SKSESerializationInterface g_interface{ 4, &SetUniqueID, &SetRevertCallback, &SetSaveCallback, &SetLoadCallback, &SetFormDeleteCallback,
			&WriteRecord, &OpenRecord, &WriteRecordData, &GetNextRecordInfo, &ReadRecordData, &ResolveHandle, &ResolveFormId };

		// ---- SKSE 本体の領域(識別番号 0)----
		void SaveCore()
		{
			if (auto* dh = DataHandlerPtr()) {
				auto        count = ReadAt<std::uint32_t>(dh, 0x694 + 0x08);
				auto* const* mods = reinterpret_cast<void* const*>(dh + 0x694 + 0x0C);
				if (count > 0xFF) count = 0xFF;
				OpenRecord(kChunk_MODS, 0);
				const auto n = static_cast<std::uint8_t>(count);
				WriteRecordData(&n, sizeof(n));
				for (std::uint32_t i = 0; i < count; ++i) {
					const char* name = mods[i] ? ModInfo::Name(mods[i]) : "";
					const auto  len = static_cast<std::uint16_t>(std::strlen(name));
					WriteRecordData(&len, sizeof(len));
					WriteRecordData(name, len);
				}
			}
			if (g_core.save) g_core.save();
		}

		bool ReadName(char (&a_name)[0x104])
		{
			std::uint16_t len = 0;
			if (ReadRecordData(&len, sizeof(len)) != sizeof(len) || len >= sizeof(a_name)) return false;
			if (ReadRecordData(a_name, len) != len) return false;
			a_name[len] = 0;
			return true;
		}

		void LoadCore()
		{
			std::uint32_t type = 0, version = 0, length = 0;
			char          name[0x104]{};
			while (GetNextRecordInfo(&type, &version, &length)) {
				if (type == kChunk_MODS) {
					std::uint8_t count = 0;
					ReadRecordData(&count, sizeof(count));
					g_savedModCount = 0;
					for (std::uint32_t i = 0; i < count; ++i) {
						if (!ReadName(name)) return;
						g_savedModIndexMap[i] = CurrentIndexOf(name);
						g_savedModCount = i + 1;
					}
				} else if (g_core.load) {
					// Skyshim 自身の記録(イベントの登録など)。SKSE 1.7.3 が書いた記録('MENR' など)は、形式が違うので events.cpp が読み飛ばす。
					g_core.load(type, version, length);
				}
			}
		}

		// プラグインの関数を呼ぶ。C++ の例外は、ほかのプラグインの保存を止めないように、ここで受ける(SKSE と同じ)。
		void Call(EventCallback a_callback, const char* a_what, std::uint32_t a_uid)
		{
			try {
				a_callback(&g_interface);
			} catch (...) {
				Log("PLUGIN_COSAVE exception in the %s callback of plugin %08X", a_what, a_uid);
			}
		}

		bool AnyPlugin()
		{
			for (const auto& p : g_plugins)
				if (p.hadUID && p.save) return true;
			return false;
		}

		std::string FileName() { return g_savePath.filename().string(); }
	}

	void Init(LogFn a_log, std::uint32_t a_skseVersion, std::uint32_t a_runtimeVersion)
	{
		g_log = a_log;
		g_skseVersion = a_skseVersion;
		g_runtimeVersion = a_runtimeVersion;
	}

	void* Interface() { return &g_interface; }

	void SetSaveName(const std::string& a_name)
	{
		if (a_name.empty()) {
			g_savePath.clear();
			return;
		}
		g_savePath = SaveDir() / (StripEss(a_name) + ".skse");
	}

	void Forget(std::uint32_t a_plugin)
	{
		if (a_plugin < g_plugins.size()) g_plugins[a_plugin] = PluginCallbacks{};
	}

	void          SetCoreData(const CoreData& a_core) { g_core = a_core; }
	bool          WriteCoreRecord(std::uint32_t a_type, std::uint32_t a_version, const void* a_buf, std::uint32_t a_length) { return WriteRecord(a_type, a_version, a_buf, a_length); }
	std::uint32_t ReadCoreData(void* a_buf, std::uint32_t a_length) { return ReadRecordData(a_buf, a_length); }
	bool          ResolveSavedHandle(std::uint64_t a_handle, std::uint64_t* a_out) { return ResolveHandle(a_handle, a_out); }

	void Revert()
	{
		g_savedModCount = 0;
		if (g_core.revert) g_core.revert();
		for (const auto& p : g_plugins)
			if (p.revert) Call(p.revert, "revert", p.uid);
	}

	void FormDeleted(std::uint64_t a_handle)
	{
		for (const auto& p : g_plugins)
			if (p.formDelete) p.formDelete(a_handle);
	}

	void Save()
	{
		if (g_savePath.empty()) {
			Log("PLUGIN_COSAVE_SAVE=skipped (the save name is unknown)");
			return;
		}
		if (!AnyPlugin() && !(g_core.hasData && g_core.hasData())) {
			// 保存するものが無いときは、.skse を作らない。同じ名前の古い .skse が残っていたら消す
			// (上書きセーブで、前のセーブの .skse が残り、あとで古い中身を読むのを防ぐ。docs\PROBLEMS.md の問題 44)。
			std::error_code ec;
			if (std::filesystem::remove(g_savePath, ec)) Log("PLUGIN_COSAVE_SAVE=none (removed the stale %s; nothing to save)", FileName().c_str());
			return;
		}
		g_file = _wfopen(g_savePath.c_str(), L"wb");
		if (!g_file) {
			Log("PLUGIN_COSAVE_SAVE=FAIL (cannot create %s)", FileName().c_str());
			return;
		}

		Header header{ kSignature, kFormatVersion, g_skseVersion, g_runtimeVersion, 0 };
		std::fwrite(&header, sizeof(header), 1, g_file);  // プラグインの数は、最後に書き直す

		const auto finishPlugin = [&] {
			FlushWriteChunk();
			if (!g_pluginHeader.numChunks) return;
			const std::int64_t cur = Tell();
			Seek(g_pluginHeaderOffset);
			std::fwrite(&g_pluginHeader, sizeof(g_pluginHeader), 1, g_file);
			Seek(cur);
			++header.numPlugins;
		};

		// SKSE 本体の領域(識別番号 0)を最初に書く(SKSE 1.7.3 でも、本体の受け口が最初に登録される)。
		g_pluginHeader = { 0, 0, 0 };
		g_chunkOpen = false;
		SaveCore();
		finishPlugin();

		for (const auto& p : g_plugins) {
			if (!p.save || !p.hadUID) continue;
			g_pluginHeader = { p.uid, 0, 0 };
			g_chunkOpen = false;
			Call(p.save, "save", p.uid);
			finishPlugin();
		}

		Seek(0);
		std::fwrite(&header, sizeof(header), 1, g_file);
		std::fclose(g_file);
		g_file = nullptr;
		Log("PLUGIN_COSAVE_SAVE=PASS %s (sections=%u)", FileName().c_str(), header.numPlugins);
	}

	void Load()
	{
		if (g_savePath.empty()) {
			Log("PLUGIN_COSAVE_LOAD=skipped (the save name is unknown)");
			return;
		}
		g_file = _wfopen(g_savePath.c_str(), L"rb");
		if (!g_file) {
			// .skse が無いセーブ(SKSE も Skyshim も使わずに作ったもの)。SKSE と同じく、何も呼ばない。
			Log("PLUGIN_COSAVE_LOAD=none (%s does not exist)", FileName().c_str());
			return;
		}

		_fseeki64(g_file, 0, SEEK_END);
		const std::int64_t size = Tell();
		Seek(0);

		Header        header{};
		std::uint32_t sections = 0;
		if (std::fread(&header, sizeof(header), 1, g_file) != 1 || header.signature != kSignature || header.formatVersion == 0 || header.formatVersion > kFormatVersion) {
			Log("PLUGIN_COSAVE_LOAD=FAIL (%s: not an SKSE co-save, or a newer format)", FileName().c_str());
		} else {
			for (auto& p : g_plugins) p.hadData = false;

			while (size - Tell() >= static_cast<std::int64_t>(sizeof(PluginHeader))) {
				if (std::fread(&g_pluginHeader, sizeof(g_pluginHeader), 1, g_file) != 1) break;
				const std::int64_t expected = Tell() + g_pluginHeader.length;
				const auto         uid = g_pluginHeader.signature;
				g_chunkOpen = false;
				++sections;

				if (uid == 0) {
					LoadCore();
				} else {
					PluginCallbacks* info = nullptr;
					for (auto& p : g_plugins)
						if (p.hadUID && p.uid == uid) info = &p;
					if (info) {
						info->hadData = true;
						if (info->load) Call(info->load, "load", uid);
					} else {
						Log("PLUGIN_COSAVE plugin %08X has data in the co-save but is not loaded", uid);
					}
				}
				// プラグインが全部を読まなかったときも、次のプラグインの先頭へ進める。
				Seek(expected);
			}

			// データが無かったプラグインにも、読み込みの関数を呼ぶ(SKSE と同じ)。
			g_pluginHeader = { 0, 0, 0 };
			g_chunkOpen = false;
			for (const auto& p : g_plugins)
				if (!p.hadData && p.load) Call(p.load, "load", p.uid);
			Log("PLUGIN_COSAVE_LOAD=PASS %s (sections=%u, saved mods=%u)", FileName().c_str(), sections, g_savedModCount);
		}

		std::fclose(g_file);
		g_file = nullptr;
	}

	void DeleteSave(const std::string& a_name)
	{
		if (a_name.empty()) return;
		const auto      base = SaveDir() / StripEss(a_name);
		auto            ess = base, skse = base;
		ess += ".ess";
		skse += ".skse";
		std::error_code ec;
		if (!std::filesystem::exists(ess, ec) && std::filesystem::exists(skse, ec)) {
			std::filesystem::remove(skse, ec);
			Log("PLUGIN_COSAVE_DELETE %s", skse.filename().string().c_str());
		}
	}
}
