// Skyshim LE のプラグインの読み込みを確かめるための、最小の SKSE プラグイン(32 ビット)。
// SKSE 1.7.3 の PluginAPI.h と同じ配置の構造体だけを使い、呼ばれたことを
// <Documents>\My Games\Skyrim\SKSE\skyshim_test_plugin.log に書く。ゲームには入れない(SKYSHIM_PLUGIN_DIR で指定して試す)。
#include <windows.h>
#include <shlobj.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace
{
	FILE* g_log = nullptr;

	void Log(const char* a_fmt, ...)
	{
		if (!g_log) {
			char docs[MAX_PATH]{};
			if (FAILED(SHGetFolderPathA(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs))) return;
			char path[MAX_PATH]{};
			snprintf(path, sizeof(path), "%s\\My Games\\Skyrim\\SKSE\\skyshim_test_plugin.log", docs);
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

	struct ScaleformInterface
	{
		std::uint32_t interfaceVersion;
		bool          (*Register)(const char*, bool (*)(void*, void*));
		void          (*RegisterForInventory)(void (*)(void*, void*, void*));
	};

	struct SerializationInterface
	{
		std::uint32_t version;
		void          (*SetUniqueID)(PluginHandle, std::uint32_t);
	};

	struct TaskInterface
	{
		std::uint32_t interfaceVersion;
		void          (*AddTask)(TaskDelegate*);
		void          (*AddUITask)(TaskDelegate*);
	};

	struct PapyrusInterface
	{
		std::uint32_t interfaceVersion;
		bool          (*Register)(bool (*)(void*));
	};

	struct MessagingInterface
	{
		std::uint32_t interfaceVersion;
		bool          (*RegisterListener)(PluginHandle, const char*, void (*)(Message*));
		bool          (*Dispatch)(PluginHandle, std::uint32_t, void*, std::uint32_t, const char*);
		void*         (*GetEventDispatcher)(std::uint32_t);
	};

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
		// kMessage_DataLoaded(8)で、メインスレッドの処理を 1 つ頼む。
		if (a_msg->type == 8 && g_task) g_task->AddTask(new TestTask);
	}

	bool OnPapyrus(void* a_registry)
	{
		Log("PAPYRUS registry=%p thread=%lu", a_registry, GetCurrentThreadId());
		return true;
	}

	bool OnScaleform(void* a_view, void* a_root)
	{
		static int count = 0;
		if (count++ < 3) Log("SCALEFORM view=%p root=%p", a_view, a_root);
		return true;
	}
}

extern "C" __declspec(dllexport) bool SKSEPlugin_Query(const SKSEInterface* a_skse, PluginInfo* a_info)
{
	a_info->infoVersion = 1;
	a_info->name = "skyshim_test_plugin";
	a_info->version = 1;
	Log("QUERY skse=%08X runtime=%08X editor=%u release=%u", a_skse->skseVersion, a_skse->runtimeVersion, a_skse->isEditor, a_skse->GetReleaseIndex());
	return a_skse->isEditor == 0 && a_skse->runtimeVersion == 0x09200000;
}

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const SKSEInterface* a_skse)
{
	g_handle = a_skse->GetPluginHandle();
	auto* scaleform = static_cast<ScaleformInterface*>(a_skse->QueryInterface(1));
	auto* papyrus = static_cast<PapyrusInterface*>(a_skse->QueryInterface(2));
	auto* serialization = static_cast<SerializationInterface*>(a_skse->QueryInterface(3));
	g_task = static_cast<TaskInterface*>(a_skse->QueryInterface(4));
	auto* messaging = static_cast<MessagingInterface*>(a_skse->QueryInterface(5));
	Log("LOAD handle=%u scaleform=%u papyrus=%u serialization=%u task=%u messaging=%u (interface versions; 0 = missing)", g_handle,
		scaleform ? scaleform->interfaceVersion : 0, papyrus ? papyrus->interfaceVersion : 0, serialization ? serialization->version : 0,
		g_task ? g_task->interfaceVersion : 0, messaging ? messaging->interfaceVersion : 0);
	if (!scaleform || !papyrus || !serialization || !g_task || !messaging) return false;

	Log("REGISTER listener=%d scaleform=%d papyrus=%d", messaging->RegisterListener(g_handle, "SKSE", &OnMessage) ? 1 : 0,
		scaleform->Register("skyshim_test_plugin", &OnScaleform) ? 1 : 0, papyrus->Register(&OnPapyrus) ? 1 : 0);
	for (std::uint32_t i = 0; i < 5; ++i) Log("EVENT_DISPATCHER %u = %p", i, messaging->GetEventDispatcher(i));
	return true;
}
