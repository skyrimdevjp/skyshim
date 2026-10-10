// Actor Limit Fix を、Skyshim の内蔵のプラグインとして登録する(actorlimitfix.h)。
// 取り込んだソース(ActorLimitFix と、このプラグイン用の Shared)は skyshim_kernalsegg.dll に入っている(Scrambled Bugs と同じ。問題 61)。
#include "actorlimitfix.h"

#include <windows.h>

#include <filesystem>

#include "../plugins/plugin_host.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace skyshim::actorlimitfix
{
	bool Register(LogFn a_log, const wchar_t*)
	{
		wchar_t self[MAX_PATH]{};
		GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), self, MAX_PATH);
		const auto dll = std::filesystem::path(self).parent_path() / L"skyshim_kernalsegg.dll";
		HMODULE    module = LoadLibraryW(dll.c_str());
		void*      query = module ? reinterpret_cast<void*>(GetProcAddress(module, "ActorLimitFix_SKSEPlugin_Query")) : nullptr;
		void*      load = module ? reinterpret_cast<void*>(GetProcAddress(module, "ActorLimitFix_SKSEPlugin_Load")) : nullptr;
		if (!query || !load) {
			// 内蔵が使えないときは、外部の ActorLimitFix.dll があれば、それを今までどおり読み込む(SetSkipped しない)。
			if (a_log) a_log("ACTOR_LIMIT_FIX=FAIL (skyshim_kernalsegg.dll not loaded or entry points missing; error %lu; %s)", GetLastError(), dll.string().c_str());
			return false;
		}
		skyshim::plugins::AddInternalPlugin("ActorLimitFix (built-in)", query, load);
		skyshim::plugins::SetSkipped(L"ActorLimitFix.dll", "built-in Actor Limit Fix is active");
		if (a_log) a_log("ACTOR_LIMIT_FIX=registered (built-in Actor Limit Fix 5 in skyshim_kernalsegg.dll; settings=Data/SKSE/Plugins/ActorLimitFix.json; log=ActorLimitFix.log)");
		return true;
	}
}
