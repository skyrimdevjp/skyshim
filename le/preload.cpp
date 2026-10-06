// ゲームの静的な初期化より前に行う処理(Skyrim LE)。preload.h を参照。
//
// 呼ばれる時点: C ランタイムの初期化が GetCommandLineA を呼んだとき(静的な初期化子とゲームのメモリーの初期化より前)。
// SKSE Plugin Preloader(meh321 作、ゲームのフォルダに置く d3dx9_42.dll)が、同じ関数の取り込み表の項目に割り込んで、
// 同じ時点でプリロードを行う。Crash Fixes の UseOSAllocators などは、この時点でなければ入れられない。
#include "preload.h"

#include "crashfixes/crashfixes.h"

#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace skyshim::le::preload
{
	namespace
	{
		bool g_crashFixes = false;

		std::filesystem::path GameDir()
		{
			wchar_t exe[MAX_PATH]{};
			GetModuleFileNameW(nullptr, exe, MAX_PATH);
			return std::filesystem::path(exe).parent_path();
		}

		// <Documents>\My Games\Skyrim\Skyshim(ログのフォルダ。止めるための目印のファイルを置く場所)。
		std::filesystem::path LogDir()
		{
			wchar_t docs[MAX_PATH]{};
			if (FAILED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs))) return {};
			return std::filesystem::path(docs) / L"My Games" / L"Skyrim" / L"Skyshim";
		}

		// 目印のファイル(ログのフォルダの a_file)か、環境変数 a_env があれば真。
		bool SwitchedOff(const wchar_t* a_file, const wchar_t* a_env, int& a_byFile, int& a_byEnv)
		{
			std::error_code ec;
			const auto      dir = LogDir();
			a_byFile = !dir.empty() && std::filesystem::exists(dir / a_file, ec) ? 1 : 0;
			a_byEnv = GetEnvironmentVariableW(a_env, nullptr, 0) != 0 ? 1 : 0;
			return a_byFile || a_byEnv;
		}

		std::string Utf8(const std::wstring& a_text)
		{
			if (a_text.empty()) return {};
			const int   n = WideCharToMultiByte(CP_UTF8, 0, a_text.c_str(), static_cast<int>(a_text.size()), nullptr, 0, nullptr, nullptr);
			std::string out(static_cast<std::size_t>(n > 0 ? n : 0), '\0');
			if (n > 0) WideCharToMultiByte(CP_UTF8, 0, a_text.c_str(), static_cast<int>(a_text.size()), out.data(), n, nullptr, nullptr);
			return out;
		}

		// プラグインを探すフォルダ: <ゲーム>\Data\SKSE\Plugins と、環境変数 SKYSHIM_PLUGIN_DIR(plugin_host と同じ)。
		std::vector<std::filesystem::path> PluginDirs()
		{
			std::vector<std::filesystem::path> dirs{ GameDir() / L"Data" / L"SKSE" / L"Plugins" };
			wchar_t                            extra[MAX_PATH]{};
			if (GetEnvironmentVariableW(L"SKYSHIM_PLUGIN_DIR", extra, MAX_PATH)) dirs.emplace_back(extra);
			return dirs;
		}

		// ゲームのフォルダに置いた d3dx9_42.dll(SKSE Plugin Preloader)が読み込まれているか(本物の D3DX は System32 にある)。SE 版と同じ判定。
		bool HasPreloaderDll()
		{
			HMODULE h = GetModuleHandleW(L"d3dx9_42.dll");
			if (!h) return false;
			wchar_t dll[MAX_PATH]{};
			GetModuleFileNameW(h, dll, MAX_PATH);
			std::error_code ec;
			return std::filesystem::equivalent(std::filesystem::path(dll).parent_path(), GameDir(), ec);
		}

		// a_dir の「<名前>_preload.txt」に対応する <名前>.dll のフルパス(DLL があるものだけ)を、名前の順に返す。
		std::vector<std::wstring> ListPreloadDlls(const std::filesystem::path& a_dir)
		{
			static const wchar_t kSuffix[] = L"_preload.txt";
			const std::size_t    suffixLen = std::size(kSuffix) - 1;
			std::vector<std::wstring> out;
			WIN32_FIND_DATAW          fd{};
			HANDLE                    h = FindFirstFileW((a_dir / L"*_preload.txt").c_str(), &fd);
			if (h == INVALID_HANDLE_VALUE) return out;
			do {
				if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
				const std::wstring name = fd.cFileName;
				if (name.size() <= suffixLen || _wcsicmp(name.c_str() + name.size() - suffixLen, kSuffix) != 0) continue;
				const std::wstring dll = (a_dir / (name.substr(0, name.size() - suffixLen) + L".dll")).wstring();
				if (GetFileAttributesW(dll.c_str()) != INVALID_FILE_ATTRIBUTES) out.push_back(dll);
			} while (FindNextFileW(h, &fd));
			FindClose(h);
			std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
			return out;
		}

		std::wstring FileName(const std::wstring& a_path) { return a_path.substr(a_path.find_last_of(L"\\/") + 1); }

		// ---- 1. SKSE のメモリーの設定 ----
		// SKSE 1.7.3 と同じく、Data\SKSE\SKSE.ini の [Memory] の DefaultHeapInitialAllocMB と ScrapHeapSizeMB で、
		// ゲームのメモリーの領域の大きさを変える。値が無ければ、ゲームの値のまま(SKSE と同じ)。
		// 書き換える 2 か所は、書き換えの前に、ゲームの値(512 MB と 256 MB)が入っていることを確かめる。
		bool ReadU32(std::uintptr_t a_addr, std::uint32_t& a_value)
		{
			__try {
				a_value = *reinterpret_cast<const std::uint32_t*>(a_addr);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		bool WriteU32(std::uintptr_t a_addr, std::uint32_t a_value)
		{
			DWORD old;
			if (!VirtualProtect(reinterpret_cast<void*>(a_addr), 4, PAGE_EXECUTE_READWRITE, &old)) return false;
			*reinterpret_cast<std::uint32_t*>(a_addr) = a_value;
			VirtualProtect(reinterpret_cast<void*>(a_addr), 4, old, &old);
			FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(a_addr), 4);
			return true;
		}

		void ApplyMemorySettings(LogFn a_log)
		{
			constexpr std::uint32_t kVanillaDefaultMB = 256 + 256, kVanillaScrapMB = 256;
			constexpr std::uint32_t kMaxDefaultMB = 1024 + 256, kMaxScrapMB = 512;
			constexpr std::uintptr_t kDefaultHeapSite = 0x00687E87 + 2;  // 値は、あとで 1024 * 1024 を掛けられる
			constexpr std::uintptr_t kScrapHeapSite = 0x00A4E6BE + 1;    // VirtualAlloc にそのまま渡される(バイト数)

			const std::wstring ini = (GameDir() / L"Data" / L"SKSE" / L"SKSE.ini").wstring();
			std::uint32_t      defaultMB = GetPrivateProfileIntW(L"Memory", L"DefaultHeapInitialAllocMB", kVanillaDefaultMB, ini.c_str());
			std::uint32_t      scrapMB = GetPrivateProfileIntW(L"Memory", L"ScrapHeapSizeMB", kVanillaScrapMB, ini.c_str());
			if (defaultMB == kVanillaDefaultMB && scrapMB == kVanillaScrapMB) {
				a_log("SKSE_MEMORY=vanilla (no [Memory] override in Data\\SKSE\\SKSE.ini)");
				return;
			}
			if (defaultMB > kMaxDefaultMB) { a_log("SKSE_MEMORY default heap %uMB is too large, clamped to %uMB", defaultMB, kMaxDefaultMB); defaultMB = kMaxDefaultMB; }
			if (scrapMB > kMaxScrapMB) { a_log("SKSE_MEMORY scrap heap %uMB is too large, clamped to %uMB", scrapMB, kMaxScrapMB); scrapMB = kMaxScrapMB; }

			std::uint32_t curDefault = 0, curScrap = 0;
			if (!ReadU32(kDefaultHeapSite, curDefault) || !ReadU32(kScrapHeapSite, curScrap) ||
				curDefault != kVanillaDefaultMB || curScrap != kVanillaScrapMB * 1024 * 1024) {
				a_log("SKSE_MEMORY=FAIL (unexpected values at %08X=%08X, %08X=%08X; not written)", static_cast<unsigned>(kDefaultHeapSite), curDefault,
					static_cast<unsigned>(kScrapHeapSite), curScrap);
				return;
			}
			const bool ok = WriteU32(kDefaultHeapSite, defaultMB) && WriteU32(kScrapHeapSite, scrapMB * 1024 * 1024);
			a_log("SKSE_MEMORY=%s default heap=%uMB (effective %uMB if not preloading animations) scrap heap=%uMB", ok ? "PASS" : "FAIL", defaultMB,
				defaultMB - 256, scrapMB);
		}

		// ---- 2. 取り込んだ Crash Fixes ----
		// 止める方法: ログのフォルダに nocrashfixes.txt を置くか、環境変数 SKYSHIM_NO_CRASH_FIXES を設定する
		// (そのときは、外部の CrashFixPlugin.dll が今までどおり読み込まれる)。
		// ゲームのフォルダのプリローダー(d3dx9_42.dll)が外部の CrashFixPlugin.dll をプリロードする構成では、そちらに任せる(SE 版の Engine Fixes と同じ)。
		void PreloadCrashFixes(LogFn a_log)
		{
			int byFile = 0, byEnv = 0;
			if (SwitchedOff(L"nocrashfixes.txt", L"SKYSHIM_NO_CRASH_FIXES", byFile, byEnv)) {
				a_log("CRASH_FIXES=off (nocrashfixes.txt=%d SKYSHIM_NO_CRASH_FIXES=%d)", byFile, byEnv);
				return;
			}
			if (HasPreloaderDll()) {
				std::error_code ec;
				for (const auto& dir : PluginDirs()) {
					if (std::filesystem::exists(dir / L"CrashFixPlugin.dll", ec) && std::filesystem::exists(dir / L"CrashFixPlugin_preload.txt", ec)) {
						a_log("CRASH_FIXES=off (d3dx9_42.dll in the game folder preloads the external CrashFixPlugin.dll)");
						return;
					}
				}
			}
			g_crashFixes = crashfixes::Preload(a_log);
		}

		// DLL を読み込む。DllMain の中の例外を捕まえたら偽(SKSE Plugin Preloader と同じ)。
		bool LoadGuarded(const wchar_t* a_path, HMODULE& a_module, DWORD& a_error)
		{
			__try {
				a_module = LoadLibraryW(a_path);
				if (!a_module) a_error = GetLastError();
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		// ---- 3. プリロード ----
		// SKSE Plugin Preloader と同じく、DLL を LoadLibrary するだけ(初期化は DLL の DllMain が行う。SE 版と違い、Initialize は呼ばない)。
		void PreloadPlugins(LogFn a_log)
		{
			std::vector<std::wstring> dlls;
			for (const auto& dir : PluginDirs()) {
				const auto found = ListPreloadDlls(dir);
				dlls.insert(dlls.end(), found.begin(), found.end());
			}
			if (g_crashFixes) {
				std::erase_if(dlls, [a_log](const std::wstring& a_dll) {
					if (_wcsicmp(FileName(a_dll).c_str(), L"CrashFixPlugin.dll") != 0) return false;
					a_log("PLUGIN_PRELOAD file=CrashFixPlugin.dll status=skipped (built-in Crash Fixes is active)");
					return true;
				});
			}
			if (dlls.empty()) return;
			if (HasPreloaderDll()) {
				a_log("PLUGIN_PRELOAD=skipped (d3dx9_42.dll in the game folder preloads the plugins; %u marked)", static_cast<unsigned>(dlls.size()));
				return;
			}
			for (const auto& dll : dlls) {
				const std::string file = Utf8(FileName(dll));
				HMODULE           module = nullptr;
				DWORD             error = 0;
				const bool        crashed = !LoadGuarded(dll.c_str(), module, error);
				if (crashed) a_log("PLUGIN_PRELOAD file=%s status=FAILED (exception while loading)", file.c_str());
				else if (!module) a_log("PLUGIN_PRELOAD file=%s status=FAILED (LoadLibrary error %lu)", file.c_str(), error);
				else a_log("PLUGIN_PRELOAD file=%s status=loaded", file.c_str());
			}
		}
	}

	void Run(LogFn a_log)
	{
		ApplyMemorySettings(a_log);

		// プラグインを止める目印(plugin_host と同じ)があれば、Crash Fixes とプリロードも行わない。
		int byFile = 0, byEnv = 0;
		if (SwitchedOff(L"noplugins.txt", L"SKYSHIM_NO_PLUGINS", byFile, byEnv)) {
			a_log("PRELOAD=off (noplugins.txt=%d SKYSHIM_NO_PLUGINS=%d)", byFile, byEnv);
			return;
		}
		PreloadCrashFixes(a_log);
		PreloadPlugins(a_log);
	}

	bool CrashFixesActive() { return g_crashFixes; }
}
