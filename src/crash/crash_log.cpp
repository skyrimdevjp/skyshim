// クラッシュの記録(SE/AE)。Win32 と dbghelp だけを使う(CommonLib のヘッダーは取り込まない。ゲームの中身の説明は、Describers で受け取る)。
#include "crash_log.h"

#include <windows.h>
#include <dbghelp.h>
#include <dxgi.h>
#include <psapi.h>
#include <intrin.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "version.lib")

namespace skyshim::crash
{
	namespace
	{
		LogFn                        g_log = nullptr;
		wchar_t                      g_logDir[MAX_PATH]{};
		char                         g_version[64]{};
		Describers                   g_describers{};
		LPTOP_LEVEL_EXCEPTION_FILTER g_previous = nullptr;
		volatile long                g_busy = 0;
		std::FILE*                   g_file = nullptr;
		bool                         g_symbols = false;
		std::wstring                 g_symbolDirs;  // AddSymbolDir で足した .pdb の置き場所(';' 区切り)。起動時に作り、あとは変えない

		struct Module
		{
			std::uintptr_t base = 0;
			std::uintptr_t size = 0;
			wchar_t        path[MAX_PATH]{};
			const wchar_t* Name() const { const wchar_t* s = wcsrchr(path, L'\\'); return s ? s + 1 : path; }
		};

		// 記録に 1 行書く。
		void W(const char* a_fmt, ...)
		{
			if (!g_file) return;
			va_list a;
			va_start(a, a_fmt);
			vfprintf(g_file, a_fmt, a);
			va_end(a);
			fputc('\n', g_file);
			fflush(g_file);
		}

		std::string Narrow(const wchar_t* a_text)
		{
			if (!a_text || !*a_text) return {};
			const int n = WideCharToMultiByte(CP_UTF8, 0, a_text, -1, nullptr, 0, nullptr, nullptr);
			std::string out(static_cast<std::size_t>(n > 0 ? n - 1 : 0), '\0');
			if (n > 1) WideCharToMultiByte(CP_UTF8, 0, a_text, -1, out.data(), n, nullptr, nullptr);
			return out;
		}

		std::string Hex(std::uintptr_t a_value)
		{
			char buf[32];
			snprintf(buf, sizeof(buf), "0x%llX", static_cast<unsigned long long>(a_value));
			return buf;
		}

		bool Readable(std::uintptr_t a_ptr, std::size_t a_size)
		{
			// 末尾が折り返す値(たとえばレジスタの -1)は、while が 1 回も回らずに true になるので、先に弾く。ユーザー空間の外も同じ。
			const auto end = a_ptr + a_size;
			if (a_size == 0 || end < a_ptr || end > 0x00007FFFFFFFFFFFull) return false;
			auto p = a_ptr;
			while (p < end) {
				MEMORY_BASIC_INFORMATION mbi{};
				if (!VirtualQuery(reinterpret_cast<const void*>(p), &mbi, sizeof(mbi))) return false;
				if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
				p = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
			}
			return true;
		}

		template <class T>
		bool Read(std::uintptr_t a_ptr, T& a_out)
		{
			if (!Readable(a_ptr, sizeof(T))) return false;
			std::memcpy(&a_out, reinterpret_cast<const void*>(a_ptr), sizeof(T));
			return true;
		}

		std::vector<Module> ListModules()
		{
			std::vector<Module> out;
			HMODULE             handles[1024];
			DWORD               needed = 0;
			if (!EnumProcessModules(GetCurrentProcess(), handles, sizeof(handles), &needed)) return out;
			const auto count = (std::min<std::size_t>)(needed / sizeof(HMODULE), 1024);
			for (std::size_t i = 0; i < count; ++i) {
				MODULEINFO mi{};
				if (!GetModuleInformation(GetCurrentProcess(), handles[i], &mi, sizeof(mi))) continue;
				Module m;
				m.base = reinterpret_cast<std::uintptr_t>(mi.lpBaseOfDll);
				m.size = mi.SizeOfImage;
				GetModuleFileNameW(handles[i], m.path, MAX_PATH);
				out.push_back(m);
			}
			return out;
		}

		const Module* Find(const std::vector<Module>& a_mods, std::uintptr_t a_addr)
		{
			for (const auto& m : a_mods)
				if (a_addr >= m.base && a_addr < m.base + m.size) return &m;
			return nullptr;
		}

		std::string FileVersion(const wchar_t* a_path)
		{
			DWORD h = 0, size = GetFileVersionInfoSizeW(a_path, &h);
			if (!size) return {};
			std::string buf(size, '\0');
			if (!GetFileVersionInfoW(a_path, 0, size, buf.data())) return {};
			VS_FIXEDFILEINFO* fi = nullptr;
			UINT              len = 0;
			if (!VerQueryValueW(buf.data(), L"\\", reinterpret_cast<void**>(&fi), &len) || !fi) return {};
			char out[64];
			snprintf(out, sizeof(out), "%u.%u.%u.%u", HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS), LOWORD(fi->dwFileVersionLS));
			return out;
		}

		// ---- 名前の解決(dbghelp)----
		void InitSymbols(const std::vector<Module>& a_mods)
		{
			SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS);
			// 検索パス: AddSymbolDir のフォルダ(Data\SKSE\Plugins の SkyrimSE.pdb など)と、各 DLL のフォルダ(DLL と同じフォルダの .pdb)。
			// .pdb は、実行ファイルの Debug Directory の GUID と Age が一致するものだけが読まれる(dbghelp の既定)。
			std::wstring path = g_symbolDirs;
			for (const auto& m : a_mods) {
				std::wstring dir(m.path, m.Name() - m.path);
				if (dir.empty()) continue;
				if (path.find(dir) != std::wstring::npos) continue;
				if (!path.empty()) path += L';';
				path += dir;
			}
			g_symbols = SymInitializeW(GetCurrentProcess(), path.c_str(), TRUE) != FALSE;
		}

		// アドレスの関数名(+ 位置)。.pdb が無ければ空。
		std::string Symbol(std::uintptr_t a_addr)
		{
			if (!g_symbols) return {};
			alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 512]{};
			auto*                     si = reinterpret_cast<SYMBOL_INFO*>(buf);
			si->SizeOfStruct = sizeof(SYMBOL_INFO);
			si->MaxNameLen = 511;
			DWORD64 disp = 0;
			if (!SymFromAddr(GetCurrentProcess(), a_addr, &disp, si)) return {};
			std::string out = si->Name;
			out += "+" + Hex(static_cast<std::uintptr_t>(disp));
			IMAGEHLP_LINE64 line{};
			line.SizeOfStruct = sizeof(line);
			DWORD lineDisp = 0;
			if (SymGetLineFromAddr64(GetCurrentProcess(), a_addr, &lineDisp, &line) && line.FileName) {
				const char* f = strrchr(line.FileName, '\\');
				out += " (";
				out += f ? f + 1 : line.FileName;
				out += ":" + std::to_string(line.LineNumber) + ")";
			}
			return out;
		}

		// モジュール + オフセット(と関数名)。
		std::string Where(std::uintptr_t a_addr, const std::vector<Module>& a_mods)
		{
			const Module* m = Find(a_mods, a_addr);
			if (!m) return Hex(a_addr);
			std::string out = Narrow(m->Name()) + "+" + Hex(a_addr - m->base);
			const std::string sym = Symbol(a_addr);
			if (!sym.empty()) out += " " + sym;
			return out;
		}

		// ---- RTTI(MSVC、64 ビット)。仮想関数表の直前の RTTICompleteObjectLocator から、クラス名と基底クラスを読む ----
		struct Rtti
		{
			std::string    name;      // 例: TESObjectREFR
			std::string    bases;     // 基底クラスの名前を '/' でつないだもの
			std::uintptr_t describeAt = 0;  // 説明に使うアドレス(TESForm か NiObjectNET の部分の先頭。無ければオブジェクトの先頭)
		};

		// 型の記述子(TypeDescriptor)の名前。".?AVTESForm@@" → "TESForm"。
		std::string TypeName(std::uintptr_t a_td)
		{
			if (!Readable(a_td + 16, 4)) return {};
			const char* raw = reinterpret_cast<const char*>(a_td + 16);
			if (std::strncmp(raw, ".?AV", 4) != 0 && std::strncmp(raw, ".?AU", 4) != 0) return {};
			std::string name;
			for (std::size_t i = 4; i < 200; ++i) {
				if (!Readable(a_td + 16 + i, 1)) return {};
				const char c = raw[i];
				if (c == 0) break;
				if (c < 0x20) return {};
				name.push_back(c);
			}
			if (name.size() >= 2 && name.compare(name.size() - 2, 2, "@@") == 0) name.resize(name.size() - 2);
			// テンプレートや名前空間つきの名前(std::function の中身など)は、dbghelp に読める形へ戻してもらう。
			// 型の記述子の名前は、そのままでは記号の名前でないので、「型の記述子そのもの」の記号(??_R0 <名前> @8)にして渡す。
			if (name.find('@') != std::string::npos || name.find('?') != std::string::npos) {
				std::string sym = "??_R0";
				sym += raw + 1;  // 先頭の '.' は記述子の名前だけのもので、記号の名前には入らない
				sym += "@8";
				char out[512]{};
				if (UnDecorateSymbolName(sym.c_str(), out, sizeof(out), UNDNAME_NAME_ONLY) && out[0]) {
					std::string pretty = out;
					if (const auto pos = pretty.find(" `RTTI Type Descriptor'"); pos != std::string::npos) pretty.resize(pos);
					if (!pretty.empty()) return pretty;
				}
			}
			return name;
		}

		bool ReadRtti(std::uintptr_t a_object, const std::vector<Module>& a_mods, Rtti& a_out)
		{
			std::uintptr_t vtable = 0;
			if (!Read(a_object, vtable) || !Find(a_mods, vtable)) return false;
			std::uintptr_t col = 0;
			if (!Read(vtable - sizeof(void*), col)) return false;
			const Module* m = Find(a_mods, col);
			if (!m) return false;
			struct Locator { DWORD signature, offset, cdOffset, typeDescriptor, classDescriptor, self; };
			Locator loc{};
			if (!Read(col, loc) || loc.signature != 1) return false;
			const std::uintptr_t base = col - loc.self;
			if (base != m->base) return false;

			a_out.name = TypeName(base + loc.typeDescriptor);
			if (a_out.name.empty()) return false;
			a_out.describeAt = a_object;

			struct Hierarchy { DWORD signature, attributes, numBaseClasses, baseClassArray; };
			Hierarchy h{};
			if (!Read(base + loc.classDescriptor, h)) return true;
			const DWORD count = (std::min<DWORD>)(h.numBaseClasses, 24);
			for (DWORD i = 1; i < count; ++i) {  // 0 番目は自分
				DWORD rva = 0;
				if (!Read(base + h.baseClassArray + i * sizeof(DWORD), rva)) break;
				struct BaseClass { DWORD typeDescriptor, numContainedBases; int mdisp, pdisp, vdisp; DWORD attributes, classDescriptor; };
				BaseClass bc{};
				if (!Read(base + rva, bc)) break;
				const std::string name = TypeName(base + bc.typeDescriptor);
				if (name.empty()) break;
				if (!a_out.bases.empty()) a_out.bases += '/';
				a_out.bases += name;
				if ((name == "TESForm" || name == "NiObjectNET") && bc.pdisp == -1 && a_out.describeAt == a_object) a_out.describeAt = a_object + bc.mdisp;
			}
			return true;
		}

		// ゲームの中身の説明を、例外を捕まえて呼ぶ。
		bool SafeDescribe(const void* a_object, const char* a_rtti, const char* a_bases, char* a_out, std::size_t a_size)
		{
			__try {
				return g_describers.describeObject && g_describers.describeObject(a_object, a_rtti, a_bases, a_out, a_size);
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		// 表示できる文字列を指しているか。
		bool LooksLikeString(std::uintptr_t a_ptr, std::string& a_out)
		{
			a_out.clear();
			for (std::size_t i = 0; i < 128; ++i) {
				char c = 0;
				if (!Read(a_ptr + i, c)) return false;
				if (c == 0) return a_out.size() >= 4;
				if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7E) return false;
				a_out.push_back(c);
			}
			a_out += "...";
			return true;
		}

		// 値の説明(コードの場所、オブジェクト、文字列)。分からなければ空。
		std::string Describe(std::uintptr_t a_value, const std::vector<Module>& a_mods)
		{
			if (a_value < 0x10000) return {};
			if (Find(a_mods, a_value)) return Where(a_value, a_mods);
			if (!Readable(a_value, sizeof(void*))) return {};

			Rtti rtti;
			if (ReadRtti(a_value, a_mods, rtti)) {
				std::string out = "(" + rtti.name + "*)";
				char        detail[512]{};
				if (SafeDescribe(reinterpret_cast<const void*>(rtti.describeAt), rtti.name.c_str(), rtti.bases.c_str(), detail, sizeof(detail)) && detail[0]) {
					out += " ";
					out += detail;
				}
				return out;
			}

			std::string text;
			if (LooksLikeString(a_value, text)) return "\"" + text + "\"";
			return {};
		}

		const char* ExceptionName(DWORD a_code)
		{
			switch (a_code) {
			case EXCEPTION_ACCESS_VIOLATION: return "EXCEPTION_ACCESS_VIOLATION(アクセス違反)";
			case EXCEPTION_STACK_OVERFLOW: return "EXCEPTION_STACK_OVERFLOW(スタックの溢れ)";
			case EXCEPTION_ILLEGAL_INSTRUCTION: return "EXCEPTION_ILLEGAL_INSTRUCTION(不正な命令)";
			case EXCEPTION_INT_DIVIDE_BY_ZERO: return "EXCEPTION_INT_DIVIDE_BY_ZERO(0 での除算)";
			case EXCEPTION_PRIV_INSTRUCTION: return "EXCEPTION_PRIV_INSTRUCTION(特権命令)";
			case EXCEPTION_BREAKPOINT: return "EXCEPTION_BREAKPOINT";
			case EXCEPTION_IN_PAGE_ERROR: return "EXCEPTION_IN_PAGE_ERROR";
			case 0xE06D7363: return "C++ の例外(処理されなかった throw)";
			default: return "";
			}
		}

		void Emit(const char* a_line, void*) { W("  %s", a_line); }

		// メモリの状態。記録の先頭に書く(メモリ不足で落ちたときは、このあとの処理(記号の読み込みなど)も失敗しやすいので、先に残す)。
		void WriteMemory()
		{
			MEMORYSTATUSEX ms{};
			ms.dwLength = sizeof(ms);
			if (GlobalMemoryStatusEx(&ms)) {
				W("  メモリ: 物理 %llu / %llu MB、このプロセスの仮想空間の空き %llu MB", (ms.ullTotalPhys - ms.ullAvailPhys) >> 20, ms.ullTotalPhys >> 20, ms.ullAvailVirtual >> 20);
				// コミット(確保できるメモリの合計)。残りが少ないと、物理メモリが空いていても割り当てが失敗し、ゲームは null を読んで落ちる。
				W("  コミット: 残り %llu MB / 上限 %llu MB%s", ms.ullAvailPageFile >> 20, ms.ullTotalPageFile >> 20, (ms.ullAvailPageFile >> 20) < 2048 ? "  ← 残りが 2 GB 未満(メモリ不足の可能性)" : "");
			}
			PROCESS_MEMORY_COUNTERS_EX pmc{};
			pmc.cb = sizeof(pmc);
			if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) W("  このプロセス: 確保 %llu MB、使用中の物理 %llu MB", static_cast<unsigned long long>(pmc.PrivateUsage) >> 20, static_cast<unsigned long long>(pmc.WorkingSetSize) >> 20);
		}

		void WriteSystem()
		{
			// OS
			using RtlGetVersion_t = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
			RTL_OSVERSIONINFOW os{};
			os.dwOSVersionInfoSize = sizeof(os);
			if (auto* ntdll = GetModuleHandleW(L"ntdll.dll")) {
				if (auto fn = reinterpret_cast<RtlGetVersion_t>(GetProcAddress(ntdll, "RtlGetVersion"))) fn(&os);
			}
			W("  OS: Windows %lu.%lu build %lu", os.dwMajorVersion, os.dwMinorVersion, os.dwBuildNumber);
			// CPU
			int  regs[4]{};
			char brand[49]{};
			for (int i = 0; i < 3; ++i) {
				__cpuid(regs, 0x80000002 + i);
				std::memcpy(brand + i * 16, regs, 16);
			}
			SYSTEM_INFO si{};
			GetSystemInfo(&si);
			W("  CPU: %s (%lu スレッド)", brand, si.dwNumberOfProcessors);
			// GPU
			IDXGIFactory1* factory = nullptr;
			if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))) && factory) {
				IDXGIAdapter1* adapter = nullptr;
				for (UINT i = 0; factory->EnumAdapters1(i, &adapter) == S_OK; ++i) {
					DXGI_ADAPTER_DESC1 d{};
					if (SUCCEEDED(adapter->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) W("  GPU: %s (VRAM %llu MB)", Narrow(d.Description).c_str(), static_cast<unsigned long long>(d.DedicatedVideoMemory >> 20));
					adapter->Release();
				}
				factory->Release();
			}
		}

		void WriteCallStack(const CONTEXT& a_context, const std::vector<Module>& a_mods)
		{
			CONTEXT      ctx = a_context;
			STACKFRAME64 frame{};
			frame.AddrPC.Offset = ctx.Rip;
			frame.AddrPC.Mode = AddrModeFlat;
			frame.AddrFrame.Offset = ctx.Rbp;
			frame.AddrFrame.Mode = AddrModeFlat;
			frame.AddrStack.Offset = ctx.Rsp;
			frame.AddrStack.Mode = AddrModeFlat;
			for (int i = 0; i < 64; ++i) {
				if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, GetCurrentProcess(), GetCurrentThread(), &frame, &ctx, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr)) break;
				if (!frame.AddrPC.Offset) break;
				W("  [%2d] %s", i, Where(frame.AddrPC.Offset, a_mods).c_str());
			}
		}

		void WriteRegisters(const CONTEXT& c, const std::vector<Module>& a_mods)
		{
			const struct { const char* name; DWORD64 value; } regs[] = {
				{ "RAX", c.Rax }, { "RBX", c.Rbx }, { "RCX", c.Rcx }, { "RDX", c.Rdx }, { "RSI", c.Rsi }, { "RDI", c.Rdi }, { "RBP", c.Rbp }, { "RSP", c.Rsp },
				{ "R8 ", c.R8 }, { "R9 ", c.R9 }, { "R10", c.R10 }, { "R11", c.R11 }, { "R12", c.R12 }, { "R13", c.R13 }, { "R14", c.R14 }, { "R15", c.R15 }, { "RIP", c.Rip } };
			for (const auto& r : regs) {
				const std::string d = Describe(static_cast<std::uintptr_t>(r.value), a_mods);
				W("  %s 0x%016llX %s", r.name, static_cast<unsigned long long>(r.value), d.c_str());
			}
			W("  RFLAGS 0x%08lX", c.EFlags);
		}

		void WriteStack(const CONTEXT& c, const std::vector<Module>& a_mods)
		{
			const std::uintptr_t sp = static_cast<std::uintptr_t>(c.Rsp);
			for (std::size_t i = 0; i < 128; ++i) {
				std::uintptr_t v = 0;
				if (!Read(sp + i * sizeof(void*), v)) break;
				const std::string d = Describe(v, a_mods);
				W("  [RSP+0x%03zX] 0x%016llX %s", i * sizeof(void*), static_cast<unsigned long long>(v), d.c_str());
			}
		}

		void WriteCrashLog(EXCEPTION_POINTERS* a_ep)
		{
			const auto mods = ListModules();
			InitSymbols(mods);

			// ファイル名: crash-YYYY-MM-DD-HH-MM-SS.log
			std::time_t now = std::time(nullptr);
			std::tm     tm{};
			localtime_s(&tm, &now);
			wchar_t name[64];
			swprintf_s(name, L"crash-%04d-%02d-%02d-%02d-%02d-%02d.log", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
			wchar_t path[MAX_PATH];
			swprintf_s(path, L"%s\\%s", g_logDir, name);
			g_file = _wfopen(path, L"w");
			if (!g_file) {
				if (g_log) g_log("CRASH_LOG=FAIL (cannot create %s)", Narrow(path).c_str());
				return;
			}
			if (g_log) g_log("CRASH_LOG=%s", Narrow(path).c_str());
			std::fputs("\xEF\xBB\xBF", g_file);  // UTF-8 の BOM(メモ帳で日本語が読めるように)

			const auto* rec = a_ep->ExceptionRecord;
			const auto* ctx = a_ep->ContextRecord;
			const auto  addr = reinterpret_cast<std::uintptr_t>(rec->ExceptionAddress);

			W("Skyshim のクラッシュの記録");
			W("  日時: %04d-%02d-%02d %02d:%02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
			W("  ゲームの版: %s", g_version);
			W("  Skyshim の版: 0.1.0");
			W("  スレッド: %lu", GetCurrentThreadId());
			WriteMemory();
			W("");
			W("例外: %08lX %s", rec->ExceptionCode, ExceptionName(rec->ExceptionCode));
			W("  場所: %s", Where(addr, mods).c_str());
			if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters >= 2) {
				const char* kind = rec->ExceptionInformation[0] == 0 ? "読み取り" : (rec->ExceptionInformation[0] == 1 ? "書き込み" : "実行");
				W("  %s: アドレス 0x%016llX %s", kind, static_cast<unsigned long long>(rec->ExceptionInformation[1]), Describe(static_cast<std::uintptr_t>(rec->ExceptionInformation[1]), mods).c_str());
			}
			W("");
			W("呼び出しの経路(新しいものから):");
			WriteCallStack(*ctx, mods);
			W("");
			W("レジスタ:");
			WriteRegisters(*ctx, mods);
			W("");
			W("スタック(RSP から):");
			WriteStack(*ctx, mods);
			W("");
			W("環境:");
			WriteSystem();
			W("");
			W("SKSE プラグイン(Skyshim が読み込んだもの):");
			if (g_describers.listSksePlugins) g_describers.listSksePlugins(&Emit, nullptr);
			W("");
			W("ゲームのプラグイン(esp/esm/esl):");
			if (g_describers.listGamePlugins) g_describers.listGamePlugins(&Emit, nullptr);
			W("");
			W("読み込まれている DLL(.pdb が読めたものは、そのパスも):");
			for (const auto& m : mods) {
				std::string pdb;
				if (g_symbols) {
					IMAGEHLP_MODULEW64 info{};
					info.SizeOfStruct = sizeof(info);
					if (SymGetModuleInfoW64(GetCurrentProcess(), m.base, &info) && info.SymType == SymPdb && info.LoadedPdbName[0]) pdb = " pdb=" + Narrow(info.LoadedPdbName);
				}
				W("  0x%016llX-0x%016llX %s %s%s", static_cast<unsigned long long>(m.base), static_cast<unsigned long long>(m.base + m.size), Narrow(m.path).c_str(), FileVersion(m.path).c_str(), pdb.c_str());
			}
			W("");
			W("記号(.pdb)を探したフォルダ: %s", g_symbolDirs.empty() ? "(なし)" : Narrow(g_symbolDirs.c_str()).c_str());

			std::fclose(g_file);
			g_file = nullptr;
			if (g_symbols) SymCleanup(GetCurrentProcess());
		}

		volatile long g_written = 0;  // 書いた crash-*.log の数(同じ例外を VEH と上のフィルターで二重に書かない)
		bool          g_installed = false;

		// 致命的な種類の例外か(ゲームの中で捕まえられて続く種類、C++ の throw、デバッグ用の例外は除く)。
		bool IsFatal(DWORD a_code)
		{
			switch (a_code) {
			case EXCEPTION_ACCESS_VIOLATION:
			case EXCEPTION_STACK_OVERFLOW:
			case EXCEPTION_ILLEGAL_INSTRUCTION:
			case EXCEPTION_INT_DIVIDE_BY_ZERO:
			case EXCEPTION_PRIV_INSTRUCTION:
			case EXCEPTION_IN_PAGE_ERROR:
			case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
			case EXCEPTION_DATATYPE_MISALIGNMENT:
			case 0xC0000409:  // STATUS_STACK_BUFFER_OVERRUN(__fastfail、/GS のクッキーの破損)
			case 0xC0000374:  // STATUS_HEAP_CORRUPTION
				return true;
			default:
				return false;
			}
		}

		void TryWrite(EXCEPTION_POINTERS* a_ep)
		{
			if (!g_installed || !a_ep || !a_ep->ExceptionRecord || !a_ep->ContextRecord) return;
			if (InterlockedExchange(&g_busy, 1) != 0) return;  // 書いている最中の例外(自分のもの、他のスレッドのもの)は無視
			if (g_written < 2) {  // 1 回目の例外を処理して続いたあとの、本当のクラッシュも 1 回は書く
				__try {
					WriteCrashLog(a_ep);
					InterlockedIncrement(&g_written);
				} __except (EXCEPTION_EXECUTE_HANDLER) {
					if (g_log) g_log("CRASH_LOG=FAIL (exception while writing the crash log)");
					if (g_file) { std::fclose(g_file); g_file = nullptr; }
				}
			}
			InterlockedExchange(&g_busy, 0);
		}

		// 上のフィルター(どの __try にも捕まえられなかった例外だけが来る)。ここで書くのが本筋。
		// 同じスレッドで、このフィルターの中にいるか。ほかの DLL が「前のフィルター = Skyshim」を覚えて登録し、Skyshim がそれを
		// 「前のフィルター」として覚え直すと、互いに相手を呼び合う。2 回目に入ってきたら、次へは渡さずに抜けて、循環を切る(問題 54)。
		thread_local bool t_inFilter = false;

		LONG WINAPI Filter(EXCEPTION_POINTERS* a_ep)
		{
			if (t_inFilter) return EXCEPTION_CONTINUE_SEARCH;
			t_inFilter = true;
			if (g_log && a_ep && a_ep->ExceptionRecord) g_log("CRASH_FILTER code=%08lX written=%ld", a_ep->ExceptionRecord->ExceptionCode, g_written);
			TryWrite(a_ep);
			const auto previous = g_previous;
			const LONG result = (previous && previous != &Filter) ? previous(a_ep) : EXCEPTION_CONTINUE_SEARCH;
			t_inFilter = false;
			return result;
		}
	}

	void OnFirstChance(void* a_ep)
	{
		if (!g_installed) return;
		auto* ep = static_cast<EXCEPTION_POINTERS*>(a_ep);
		// ゲームや他の DLL が上のフィルターを置き換えていたら、戻す(置き換えたものは g_previous に残し、Filter から呼ぶ)。
		// 置き換えが無いと、上のフィルターまで届かない(1 回目の確認では、ゲームが WinMain のあとで置き換えていて、届かなかった)。
		if (auto* cur = SetUnhandledExceptionFilter(&Filter); cur && cur != &Filter) {
			static LPTOP_LEVEL_EXCEPTION_FILTER logged = nullptr;
			g_previous = cur;
			// 同じ相手(ゲーム、Crash Logger など)に何度も置き換えられるので、ログは相手が変わったときだけ。
			if (g_log && logged != cur) { logged = cur; g_log("CRASH_HANDLER re-asserted (top-level filter had been replaced by %p)", reinterpret_cast<void*>(cur)); }
		}
		if (!ep || !ep->ExceptionRecord) return;
		// 1 回目の例外の時点では、ゲームの __try に捕まえられて続くものか、本当のクラッシュかは分からないので、ここでは書かない。
		// ただし、スタックの保護(/GS)の破損とヒープの破損は、上のフィルターを通らずにプロセスが終わるので、その場で書く。
		const DWORD code = ep->ExceptionRecord->ExceptionCode;
		if (code == 0xC0000409 || code == 0xC0000374) TryWrite(ep);
	}

	void Install(LogFn a_log, const wchar_t* a_logDir, const char* a_version)
	{
		g_log = a_log;
		wcsncpy_s(g_logDir, a_logDir ? a_logDir : L"", _TRUNCATE);
		strncpy_s(g_version, a_version ? a_version : "", _TRUNCATE);
		g_previous = SetUnhandledExceptionFilter(&Filter);
		g_installed = true;
		if (g_log) g_log("CRASH_HANDLER=PASS (unhandled exception filter; previous=%p)", reinterpret_cast<void*>(g_previous));
	}

	void SetDescribers(const Describers& a_describers) { g_describers = a_describers; }

	void AddSymbolDir(const wchar_t* a_dir)
	{
		if (!a_dir || !*a_dir) return;
		const DWORD attr = GetFileAttributesW(a_dir);
		if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) return;
		if (g_symbolDirs.find(a_dir) != std::wstring::npos) return;
		if (!g_symbolDirs.empty()) g_symbolDirs += L';';
		g_symbolDirs += a_dir;
		// SkyrimSE.pdb がそこに有るかも記録しておく(クラッシュしたときに読めるかの目安)。
		std::wstring pdb = std::wstring(a_dir) + L"\\SkyrimSE.pdb";
		if (g_log) g_log("CRASH_SYMBOL_DIR=%s (SkyrimSE.pdb %s)", Narrow(a_dir).c_str(), GetFileAttributesW(pdb.c_str()) != INVALID_FILE_ATTRIBUTES ? "found" : "absent");
	}

	void SelfTestCrash()
	{
		if (g_log) g_log("SELFTEST step=crash (writing to address 0x10 on purpose)");
		*reinterpret_cast<volatile int*>(static_cast<std::uintptr_t>(0x10)) = 1;
	}
}
