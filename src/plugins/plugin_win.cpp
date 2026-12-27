#include "plugin_win.h"

#include "../user_dir.h"

#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace skyshim::plugins::win
{
	std::vector<std::wstring> ListDlls(const std::wstring& a_dir)
	{
		std::vector<std::wstring> out;
		WIN32_FIND_DATAW          fd{};
		HANDLE                    h = FindFirstFileW((a_dir + L"\\*.dll").c_str(), &fd);
		if (h == INVALID_HANDLE_VALUE) return out;
		do {
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
			// 「*.dll」は、短い名前の一致で「.dll_」などの拡張子も拾うことがある。拡張子が .dll のものだけにする。
			const std::wstring name = fd.cFileName;
			if (name.size() < 4 || _wcsicmp(name.c_str() + name.size() - 4, L".dll") != 0) continue;
			out.push_back(a_dir + L"\\" + name);
		} while (FindNextFileW(h, &fd));
		FindClose(h);
		std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
		return out;
	}

	std::vector<std::wstring> ListPreloadDlls(const std::wstring& a_dir)
	{
		static const wchar_t kSuffix[] = L"_preload.txt";
		const std::size_t    suffixLen = (sizeof(kSuffix) / sizeof(wchar_t)) - 1;

		std::vector<std::wstring> out;
		WIN32_FIND_DATAW          fd{};
		HANDLE                    h = FindFirstFileW((a_dir + L"\\*_preload.txt").c_str(), &fd);
		if (h == INVALID_HANDLE_VALUE) return out;
		do {
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
			const std::wstring name = fd.cFileName;
			if (name.size() <= suffixLen || _wcsicmp(name.c_str() + name.size() - suffixLen, kSuffix) != 0) continue;
			const std::wstring dll = a_dir + L"\\" + name.substr(0, name.size() - suffixLen) + L".dll";
			if (GetFileAttributesW(dll.c_str()) != INVALID_FILE_ATTRIBUTES) out.push_back(dll);
		} while (FindNextFileW(h, &fd));
		FindClose(h);
		std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
		return out;
	}

	bool HasPreloaderDll()
	{
		HMODULE h = GetModuleHandleW(L"d3dx9_42.dll");
		if (!h) return false;
		wchar_t dll[MAX_PATH]{}, exe[MAX_PATH]{};
		GetModuleFileNameW(h, dll, MAX_PATH);
		GetModuleFileNameW(nullptr, exe, MAX_PATH);
		// フォルダの部分(最後の \ まで)が同じなら、ゲームのフォルダに置かれたもの(本物の D3DX は System32 にある)。
		const std::wstring d = dll, e = exe;
		const auto         dp = d.find_last_of(L'\\'), ep = e.find_last_of(L'\\');
		if (dp == std::wstring::npos || ep == std::wstring::npos) return false;
		return _wcsicmp(d.substr(0, dp).c_str(), e.substr(0, ep).c_str()) == 0;
	}

	bool ImportsDll(const std::wstring& a_path, const char* a_dll)
	{
		// 読み取り専用で、実行するときと同じ並びに置く(DllMain は呼ばれない)。
		const HMODULE module = LoadLibraryExW(a_path.c_str(), nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
		if (!module) return false;
		const auto* const base = reinterpret_cast<const std::uint8_t*>(reinterpret_cast<std::uintptr_t>(module) & ~std::uintptr_t{ 3 });
		const auto* const nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
		const std::size_t image = nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR_MAGIC ? nt->OptionalHeader.SizeOfImage : 0;  // 32 ビットの DLL は見ない
		const std::size_t length = std::strlen(a_dll) + 1;
		bool              found = false;
		std::size_t       at = image ? nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress : 0;
		for (; at && !found && at + sizeof(IMAGE_IMPORT_DESCRIPTOR) <= image; at += sizeof(IMAGE_IMPORT_DESCRIPTOR)) {
			const std::size_t name = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + at)->Name;
			if (!name) break;
			found = name + length <= image && _strnicmp(reinterpret_cast<const char*>(base + name), a_dll, length) == 0;
		}
		FreeLibrary(module);
		return found;
	}

	int CallVoid(void* a_fn)
	{
		__try {
			reinterpret_cast<void (*)()>(a_fn)();
			return 1;
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			return -1;
		}
	}

	void* Load(const std::wstring& a_path, unsigned long& a_error)
	{
		HMODULE h = LoadLibraryW(a_path.c_str());
		a_error = h ? 0 : GetLastError();
		if (h) skyshim::RedirectUserDir(h);
		return h;
	}

	void Free(void* a_module)
	{
		if (a_module) FreeLibrary(static_cast<HMODULE>(a_module));
	}

	void* Export(void* a_module, const char* a_name)
	{
		return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(a_module), a_name));
	}

	int CallQuery(void* a_fn, const void* a_skse, void* a_info)
	{
		__try {
			return reinterpret_cast<bool (*)(const void*, void*)>(a_fn)(a_skse, a_info) ? 1 : 0;
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			return -1;
		}
	}

	int CallLoad(void* a_fn, const void* a_skse)
	{
		__try {
			return reinterpret_cast<bool (*)(const void*)>(a_fn)(a_skse) ? 1 : 0;
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			return -1;
		}
	}

	void* AllocNear(void* a_module, std::size_t a_size)
	{
		SYSTEM_INFO si{};
		GetSystemInfo(&si);
		const std::uintptr_t gran = si.dwAllocationGranularity;
		const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(a_module) & ~(gran - 1);
		const std::uintptr_t size = (a_size + gran - 1) & ~(gran - 1);
		// 相対 32 ビットの分岐は ±2 GB まで。モジュール自体の大きさの分を残して、手前 0x70000000 の範囲で探す。
		const std::uintptr_t range = 0x70000000;
		const std::uintptr_t lowest = base > range + gran ? base - range : gran;
		if (base < size + lowest) return nullptr;

		// VirtualQuery は「指定したアドレスから上へ、同じ状態が続く範囲」を返す(空き領域の先頭は返さない)。
		// そのため、候補のアドレスを、モジュールの手前から低いほうへ割り当て単位(64 KB)ずつ動かし、
		// そこから size バイトが空いていれば確保する(SKSE の BranchTrampoline と同じ向き)。
		std::uintptr_t p = base - size;
		while (p >= lowest && p < base) {
			MEMORY_BASIC_INFORMATION mbi{};
			if (!VirtualQuery(reinterpret_cast<void*>(p), &mbi, sizeof(mbi))) break;
			std::uintptr_t next = p - gran;
			if (mbi.State == MEM_FREE) {
				if (mbi.RegionSize >= size) {
					if (void* r = VirtualAlloc(reinterpret_cast<void*>(p), size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return r;
				}
			} else {
				// 使用中: その確保の先頭より、size だけ手前まで飛ばす。
				const auto allocBase = reinterpret_cast<std::uintptr_t>(mbi.AllocationBase) & ~(gran - 1);
				if (allocBase >= size && allocBase - size < next) next = allocBase - size;
			}
			if (next >= p) break;  // 0 より下へ回り込んだ
			p = next;
		}
		return nullptr;
	}

	bool IsReadable(const void* a_ptr, std::size_t a_size)
	{
		auto       p = reinterpret_cast<std::uintptr_t>(a_ptr);
		const auto end = p + a_size;
		while (p < end) {
			MEMORY_BASIC_INFORMATION mbi{};
			if (!VirtualQuery(reinterpret_cast<const void*>(p), &mbi, sizeof(mbi))) return false;
			if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
			p = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
		}
		return true;
	}

	void* GameModule()
	{
		return GetModuleHandleW(nullptr);
	}

	void* SelfModule()
	{
		HMODULE h = nullptr;
		GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&SelfModule), &h);
		return h;
	}

	std::string Utf8(const std::wstring& a_text)
	{
		if (a_text.empty()) return {};
		const int n = WideCharToMultiByte(CP_UTF8, 0, a_text.c_str(), static_cast<int>(a_text.size()), nullptr, 0, nullptr, nullptr);
		std::string out(static_cast<std::size_t>(n > 0 ? n : 0), '\0');
		if (n > 0) WideCharToMultiByte(CP_UTF8, 0, a_text.c_str(), static_cast<int>(a_text.size()), out.data(), n, nullptr, nullptr);
		return out;
	}

	std::string ModuleNameOf(const void* a_address)
	{
		HMODULE module = nullptr;
		char    name[MAX_PATH] = "?";
		if (a_address && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<const char*>(a_address), &module))
			GetModuleFileNameA(module, name, MAX_PATH);
		const char* base = std::strrchr(name, '\\');
		return base ? base + 1 : name;
	}
}
