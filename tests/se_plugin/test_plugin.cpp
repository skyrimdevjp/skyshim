// Skyshim(SE/AE)のプラグインの読み込みとプリロードを確かめるための、最小の SKSE プラグイン(64 ビット)。
// SKSE64 の PluginAPI と同じ配置の構造体だけを使い、呼ばれたことを
// <Documents>\My Games\Skyrim Special Edition\SKSE\skyshim_test_plugin.log に書く。ゲームには入れない(SKYSHIM_PLUGIN_DIR で指定して試す)。
// 同じフォルダに skyshim_test_plugin_preload.txt(目印)があると、Skyshim が起動の最初に Initialize を呼ぶ(SSE Engine Fixes と同じ仕組み)。
#include <windows.h>
#include <shlobj.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{
	FILE* g_log = nullptr;
	bool  g_preloaded = false;

	void Log(const char* a_fmt, ...)
	{
		if (!g_log) {
			char docs[MAX_PATH]{};
			if (FAILED(SHGetFolderPathA(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs))) return;
			char path[MAX_PATH]{};
			snprintf(path, sizeof(path), "%s\\My Games\\Skyrim Special Edition\\SKSE\\skyshim_test_plugin.log", docs);
			g_log = fopen(path, "w");
			if (!g_log) return;
		}
		va_list a;
		va_start(a, a_fmt);
		vfprintf(g_log, a_fmt, a);
		va_end(a);
		fputc('\n', g_log);
		fflush(g_log);
	}

	using PluginHandle = std::uint32_t;

	struct PluginInfo
	{
		std::uint32_t infoVersion;
		const char*   name;
		std::uint32_t version;
	};

	struct SKSEInterface
	{
		std::uint32_t skseVersion;
		std::uint32_t runtimeVersion;
		std::uint32_t editorVersion;
		std::uint32_t isEditor;
		void*         (*QueryInterface)(std::uint32_t);
		PluginHandle  (*GetPluginHandle)();
		std::uint32_t (*GetReleaseIndex)();
		const void*   (*GetPluginInfo)(const char*);
	};

	struct Message
	{
		const char*   sender;
		std::uint32_t type;
		std::uint32_t dataLen;
		void*         data;
	};

	class TaskDelegate
	{
	public:
		virtual void Run() = 0;
		virtual void Dispose() = 0;
	};

	struct TaskInterface
	{
		std::uint32_t interfaceVersion;
		void          (*AddTask)(TaskDelegate*);
		void          (*AddUITask)(TaskDelegate*);
	};

	struct MessagingInterface
	{
		std::uint32_t interfaceVersion;
		bool          (*RegisterListener)(PluginHandle, const char*, void (*)(Message*));
		bool          (*Dispatch)(PluginHandle, std::uint32_t, void*, std::uint32_t, const char*);
		void*         (*GetEventDispatcher)(std::uint32_t);
	};

	struct TrampolineInterface
	{
		std::uint32_t interfaceVersion;
		void*         (*AllocateFromBranchPool)(PluginHandle, std::size_t);
		void*         (*AllocateFromLocalPool)(PluginHandle, std::size_t);
	};

	struct SerializationInterface
	{
		std::uint32_t version;
		void          (*SetUniqueID)(PluginHandle, std::uint32_t);
		void          (*SetRevertCallback)(PluginHandle, void (*)(SerializationInterface*));
		void          (*SetSaveCallback)(PluginHandle, void (*)(SerializationInterface*));
		void          (*SetLoadCallback)(PluginHandle, void (*)(SerializationInterface*));
		void          (*SetFormDeleteCallback)(PluginHandle, void (*)(std::uint64_t));
		bool          (*WriteRecord)(std::uint32_t, std::uint32_t, const void*, std::uint32_t);
		bool          (*OpenRecord)(std::uint32_t, std::uint32_t);
		bool          (*WriteRecordData)(const void*, std::uint32_t);
		bool          (*GetNextRecordInfo)(std::uint32_t*, std::uint32_t*, std::uint32_t*);
		std::uint32_t (*ReadRecordData)(void*, std::uint32_t);
		bool          (*ResolveHandle)(std::uint64_t, std::uint64_t*);
		bool          (*ResolveFormId)(std::uint32_t, std::uint32_t*);
	};

	// セーブへの保存(co-save)の確認: 保存のたびに増える数と、文字列を書き、読み込みで確かめる。
	constexpr std::uint32_t kUniqueID = 0x534B5450;     // 'SKTP'
	constexpr std::uint32_t kRecordText = 0x54455854;   // 'TEXT'
	constexpr std::uint32_t kRecordCount = 0x434E5452;  // 'CNTR'
	int                     g_saveCount = 0;

	void OnCosaveSave(SerializationInterface* a_intfc)
	{
		++g_saveCount;
		const char text[] = "skyshim co-save test";
		const bool a = a_intfc->WriteRecord(kRecordText, 1, text, sizeof(text));
		const bool b = a_intfc->OpenRecord(kRecordCount, 2) && a_intfc->WriteRecordData(&g_saveCount, sizeof(g_saveCount));
		Log("COSAVE save count=%d text=%d counter=%d", g_saveCount, a ? 1 : 0, b ? 1 : 0);
	}

	void OnCosaveLoad(SerializationInterface* a_intfc)
	{
		std::uint32_t type = 0, version = 0, length = 0;
		int           records = 0;
		while (a_intfc->GetNextRecordInfo(&type, &version, &length)) {
			++records;
			if (type == kRecordText) {
				char       text[64]{};
				const auto n = a_intfc->ReadRecordData(text, sizeof(text) - 1);
				Log("COSAVE load record=TEXT version=%u length=%u read=%u text=\"%s\"", version, length, n, text);
			} else if (type == kRecordCount) {
				int        count = -1;
				const auto n = a_intfc->ReadRecordData(&count, sizeof(count));
				Log("COSAVE load record=CNTR version=%u length=%u read=%u count=%d", version, length, n, count);
			} else {
				Log("COSAVE load record=%08X version=%u length=%u (unknown)", type, version, length);
			}
		}
		std::uint32_t resolved = 0;
		const bool    ok = a_intfc->ResolveFormId(0x00000007, &resolved);  // Skyrim.esm のフォーム(プレイヤーの元データ)
		Log("COSAVE load records=%d ResolveFormId(00000007)=%d -> %08X", records, ok ? 1 : 0, resolved);
	}

	void OnCosaveRevert(SerializationInterface*) { Log("COSAVE revert"); }

	// 最初の 4 バイト(機能の版)だけを読む。
	std::uint32_t VersionOf(void* a_interface) { return a_interface ? *static_cast<std::uint32_t*>(a_interface) : 0; }

	PluginHandle   g_handle = 0;
	TaskInterface* g_task = nullptr;

	class TestTask : public TaskDelegate
	{
	public:
		void Run() override { Log("TASK Run thread=%lu", GetCurrentThreadId()); }
		void Dispose() override { Log("TASK Dispose"); delete this; }
	};

	void OnMessage(Message* a_msg)
	{
		Log("MESSAGE type=%u sender=%s dataLen=%u thread=%lu", a_msg->type, a_msg->sender ? a_msg->sender : "(null)", a_msg->dataLen, GetCurrentThreadId());
		// kPreLoadGame(2)、kSaveGame(4)、kDeleteGame(5)のデータは、セーブの名前。
		if ((a_msg->type == 2 || a_msg->type == 4 || a_msg->type == 5) && a_msg->data) Log("  save name = \"%.*s\"", static_cast<int>(a_msg->dataLen), static_cast<const char*>(a_msg->data));
		// kDataLoaded(8)で、メインスレッドの処理を 1 つ頼む。
		if (a_msg->type == 8 && g_task) g_task->AddTask(new TestTask);
	}
}

// プリロード: ゲームの静的な初期化より前に、プリローダー(Skyshim)から呼ばれる。
extern "C" __declspec(dllexport) void __stdcall Initialize()
{
	g_preloaded = true;
	Log("INITIALIZE thread=%lu (preload: before the game's static initializers)", GetCurrentThreadId());
}

extern "C" __declspec(dllexport) bool SKSEPlugin_Query(const SKSEInterface* a_skse, PluginInfo* a_info)
{
	a_info->infoVersion = 1;
	a_info->name = "skyshim_test_plugin";
	a_info->version = 1;
	Log("QUERY skse=%08X runtime=%08X editor=%u release=%u preloaded=%d", a_skse->skseVersion, a_skse->runtimeVersion, a_skse->isEditor, a_skse->GetReleaseIndex(), g_preloaded ? 1 : 0);
	return a_skse->isEditor == 0;
}

// 1.6 以降の SKSE64 が読む、プラグインの版のデータ(SKSEPluginVersionData と同じ配置。Address Library を使う、と申告する)。
extern "C" __declspec(dllexport) struct
{
	std::uint32_t dataVersion;
	std::uint32_t pluginVersion;
	char          name[256];
	char          author[256];
	char          supportEmail[252];
	std::uint32_t versionIndependenceEx;
	std::uint32_t versionIndependence;
	std::uint32_t compatibleVersions[16];
	std::uint32_t seVersionRequired;
} SKSEPlugin_Version = { 1, 1, "skyshim_test_plugin", "skyshim", "", 0, 1 | 4, { 0 }, 0 };  // Address Library を使う + 1.6.629 以降の配置

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const SKSEInterface* a_skse)
{
	g_handle = a_skse->GetPluginHandle();
	void* const scaleform = a_skse->QueryInterface(1);
	void* const papyrus = a_skse->QueryInterface(2);
	void* const serialization = a_skse->QueryInterface(3);
	g_task = static_cast<TaskInterface*>(a_skse->QueryInterface(4));
	auto* const messaging = static_cast<MessagingInterface*>(a_skse->QueryInterface(5));
	void* const object = a_skse->QueryInterface(6);
	auto* const trampoline = static_cast<TrampolineInterface*>(a_skse->QueryInterface(7));
	Log("LOAD handle=%u preloaded=%d scaleform=%u papyrus=%u serialization=%u task=%u messaging=%u object=%u trampoline=%u (interface versions; 0 = missing)", g_handle,
		g_preloaded ? 1 : 0, VersionOf(scaleform), VersionOf(papyrus), VersionOf(serialization), VersionOf(g_task), VersionOf(messaging), VersionOf(object), VersionOf(trampoline));
	if (!g_task || !messaging || !trampoline) return false;

	Log("REGISTER listener=%d", messaging->RegisterListener(g_handle, "SKSE", &OnMessage) ? 1 : 0);
	Log("TRAMPOLINE branch=%p local=%p", trampoline->AllocateFromBranchPool(g_handle, 14), trampoline->AllocateFromLocalPool(g_handle, 14));
	if (auto* const s = static_cast<SerializationInterface*>(serialization)) {
		s->SetUniqueID(g_handle, kUniqueID);
		s->SetRevertCallback(g_handle, &OnCosaveRevert);
		s->SetSaveCallback(g_handle, &OnCosaveSave);
		s->SetLoadCallback(g_handle, &OnCosaveLoad);
		Log("COSAVE callbacks registered (uid=%08X)", kUniqueID);
	}
	// 確認用: 環境変数 SKYSHIM_TEST_PLUGIN_FAIL_LOAD があれば、登録したあとで失敗を返す(登録の取り消しの確認。docs/PROBLEMS.md の問題 49)。
	if (std::getenv("SKYSHIM_TEST_PLUGIN_FAIL_LOAD")) {
		Log("LOAD returning false after registering (test)");
		return false;
	}
	return true;
}
