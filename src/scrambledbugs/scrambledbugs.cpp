// Scrambled Bugs を、Skyshim の内蔵のプラグインとして登録する(scrambledbugs.h)。
// 取り込んだソース(ScrambledBugs、Shared)は skyshim_kernalsegg.dll に入っている(src/kernalsegg_shared/skyshim_kernalsegg.cpp。静的な初期化を、
// 元の DLL と同じくプラグインの読み込みの時点にするため。問題 61)。ここで、その DLL を読み込み、入口を内蔵のプラグインとして登録する。
#include "scrambledbugs.h"

#include <windows.h>

#include <filesystem>

#include "../plugins/plugin_host.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace skyshim::scrambledbugs
{
	bool Register(LogFn a_log, const wchar_t*)
	{
		wchar_t self[MAX_PATH]{};
		GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), self, MAX_PATH);
		const auto dll = std::filesystem::path(self).parent_path() / L"skyshim_kernalsegg.dll";
		HMODULE    module = LoadLibraryW(dll.c_str());
		void*      query = module ? reinterpret_cast<void*>(GetProcAddress(module, "ScrambledBugs_SKSEPlugin_Query")) : nullptr;
		void*      load = module ? reinterpret_cast<void*>(GetProcAddress(module, "ScrambledBugs_SKSEPlugin_Load")) : nullptr;
		if (!query || !load) {
			// 内蔵が使えないときは、外部の ScrambledBugs.dll があれば、それを今までどおり読み込む(SetSkipped しない)。
			if (a_log) a_log("SCRAMBLED_BUGS=FAIL (skyshim_kernalsegg.dll not loaded or entry points missing; error %lu; %s)", GetLastError(), dll.string().c_str());
			return false;
		}
		skyshim::plugins::AddInternalPlugin("ScrambledBugs (built-in)", query, load);
		skyshim::plugins::SetSkipped(L"ScrambledBugs.dll", "built-in Scrambled Bugs is active");
		if (a_log) a_log("SCRAMBLED_BUGS=registered (built-in Scrambled Bugs 17 in skyshim_kernalsegg.dll; settings=Data/SKSE/Plugins/ScrambledBugs.json; log=ScrambledBugs.log)");
		return true;
	}
}
