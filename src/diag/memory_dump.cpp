#include "memory_dump.h"

#include <windows.h>
#include <psapi.h>

#include <cstdio>
#include <filesystem>
#include <vector>

namespace skyshim::diag
{
	namespace
	{
		// a_begin から a_size バイトを書く。読めないページは 0 で埋める。
		bool WriteRange(const std::filesystem::path& a_file, std::uintptr_t a_begin, std::size_t a_size)
		{
			FILE* f = _wfopen(a_file.c_str(), L"wb");
			if (!f) return false;
			std::vector<unsigned char> page(0x1000);
			bool ok = true;
			for (std::size_t at = 0; at < a_size && ok; at += page.size()) {
				SIZE_T got = 0;
				if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(a_begin + at), page.data(), page.size(), &got) || got != page.size())
					std::fill(page.begin(), page.end(), static_cast<unsigned char>(0));
				ok = fwrite(page.data(), 1, page.size(), f) == page.size();
			}
			return fclose(f) == 0 && ok;
		}
	}

	void DumpMemoryIfRequested(void (*a_log)(const char*, ...))
	{
		wchar_t dirText[MAX_PATH]{};
		if (!GetEnvironmentVariableW(L"SKYSHIM_DUMP_MEMORY", dirText, MAX_PATH)) return;
		const std::filesystem::path dir(dirText);
		std::error_code             ec;
		std::filesystem::create_directories(dir, ec);

		FILE* index = _wfopen((dir / L"index.txt").c_str(), L"w");
		if (!index) { a_log("DUMP_MEMORY=FAIL (cannot create the files)"); return; }

		std::vector<HMODULE> modules(1024);
		DWORD                bytes = 0;
		if (!EnumProcessModules(GetCurrentProcess(), modules.data(), static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &bytes)) bytes = 0;
		modules.resize((std::min)(modules.size(), bytes / sizeof(HMODULE)));
		for (const HMODULE m : modules) {
			MODULEINFO mi{};
			char       name[MAX_PATH]{};
			if (!GetModuleInformation(GetCurrentProcess(), m, &mi, sizeof(mi))) continue;
			GetModuleBaseNameA(GetCurrentProcess(), m, name, MAX_PATH);
			fprintf(index, "module %llx %lx %s\n", reinterpret_cast<unsigned long long>(m), mi.SizeOfImage, name);
		}

		MODULEINFO exe{};
		GetModuleInformation(GetCurrentProcess(), GetModuleHandleW(nullptr), &exe, sizeof(exe));
		bool        ok = WriteRange(dir / L"exe.bin", reinterpret_cast<std::uintptr_t>(exe.lpBaseOfDll), exe.SizeOfImage);
		std::size_t regions = 0;
		MEMORY_BASIC_INFORMATION mbi{};
		for (std::uintptr_t at = 0; VirtualQuery(reinterpret_cast<const void*>(at), &mbi, sizeof(mbi)); at = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize) {
			constexpr DWORD exec = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
			if (mbi.State != MEM_COMMIT || mbi.Type != MEM_PRIVATE || !(mbi.Protect & exec) || (mbi.Protect & PAGE_GUARD) || mbi.RegionSize > 0x4000000) continue;
			const auto base = reinterpret_cast<unsigned long long>(mbi.BaseAddress);
			wchar_t    name[64];
			swprintf_s(name, L"region_%llx.bin", base);
			ok &= WriteRange(dir / name, base, mbi.RegionSize);
			fprintf(index, "region %llx %llx\n", base, static_cast<unsigned long long>(mbi.RegionSize));
			++regions;
		}
		ok &= fclose(index) == 0;
		a_log("DUMP_MEMORY=%s (%zu modules, %zu executable regions)", ok ? "PASS" : "FAIL", modules.size(), regions);
	}
}
