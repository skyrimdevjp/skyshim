// MOD の翻訳ファイルの読み込み(Skyrim LE)。
// ゲーム本体は、公式のマスターの翻訳しか読まない。SKSE 1.7.3 は GFxLoader の構築の直後に、plugins.txt の各プラグインについて
// Interface\Translations\<プラグイン名>_<言語>.txt(UTF-16LE、BOM 付き、"$鍵<TAB>訳")を読み、翻訳表(BSScaleformTranslator の tHashSet)に加える。
// 鍵と訳は GetCachedString で共有の文字列にする(表はポインタで比べる)。ファイルは BSA の中にもあり得るので、ゲームの BSResourceNiBinaryStream で読む。
#include "translation.h"
#include "game/ui.h"
#include "hook.h"

#include <windows.h>
#include <shlobj.h>

#include <cstdio>
#include <string>
#include <vector>

namespace skyshim::le::translation
{
	using namespace skyshim::le::game;

	namespace
	{
		void (*g_log)(const char*, ...) = nullptr;

		constexpr std::uintptr_t kHookSite = 0x0069D1D0 + 0x07D7;  // call GFxLoader::ctor
		constexpr std::uintptr_t kOriginal = 0x00A60FE0;

		// ---- 翻訳表への追加(SKSE の tHashSet::Add: 空きが無ければ倍に広げる)----
		UInt32 HashOf(const wchar_t* a_key) { UInt32 h = 0; CRC32_Calc4(&h, reinterpret_cast<UInt32>(a_key)); return h; }

		TranslationEntry* NextFreeEntry(TranslationTable& t)
		{
			if (t.freeCount == 0) return nullptr;
			for (;;) {
				t.freeOffset = (t.size - 1) & (t.freeOffset - 1);
				auto* e = &t.entries[t.freeOffset];
				if (!e->next) { --t.freeCount; return e; }
			}
		}

		// 戻り値: 1 = 追加、0 = 空きが無い、-1 = 既にある(訳を置き換える)
		int Insert(TranslationTable& t, const TranslationTableItem& a_item)
		{
			if (!t.entries) return 0;
			auto* target = &t.entries[HashOf(a_item.key) & (t.size - 1)];
			if (!target->next) { target->item = a_item; target->next = t.eolPtr; --t.freeCount; return 1; }
			for (auto* p = target; p != t.eolPtr; p = p->next)
				if (p->item.key == a_item.key) { p->item.translation = a_item.translation; return -1; }
			auto* free = NextFreeEntry(t);
			if (!free) return 0;
			auto* p = &t.entries[HashOf(target->item.key) & (t.size - 1)];
			if (target == p) {  // 同じ場所に別の鍵がある: 後ろに繋ぐ
				free->item = a_item; free->next = target->next; target->next = free;
			} else {  // 他の鎖が、この場所を借りている: その項目をどかす
				while (p->next != target) p = p->next;
				free->item = target->item; free->next = target->next; p->next = free;
				target->item = a_item; target->next = t.eolPtr;
			}
			return 1;
		}

		void CopyEntry(TranslationTable& t, const TranslationEntry* a_src)
		{
			auto* target = &t.entries[HashOf(a_src->item.key) & (t.size - 1)];
			if (!target->next) { target->item = a_src->item; target->next = t.eolPtr; --t.freeCount; return; }
			auto* free = NextFreeEntry(t);
			auto* p = &t.entries[HashOf(target->item.key) & (t.size - 1)];
			if (target == p) { free->item = a_src->item; free->next = target->next; target->next = free; return; }
			while (p->next != target) p = p->next;
			free->item = target->item; free->next = target->next; p->next = free;
			target->item = a_src->item; target->next = t.eolPtr;
		}

		void Grow(TranslationTable& t)
		{
			const UInt32 oldSize = t.size;
			const UInt32 newSize = oldSize ? oldSize * 2 : 8;
			auto* old = t.entries;
			auto* entries = static_cast<TranslationEntry*>(FormHeapAllocate(newSize * sizeof(TranslationEntry)));
			if (!entries) return;
			t.entries = entries;
			t.size = t.freeCount = t.freeOffset = newSize;
			for (UInt32 i = 0; i < newSize; ++i) entries[i].next = nullptr;
			if (old) {
				for (UInt32 i = 0; i < oldSize; ++i)
					if (old[i].next) CopyEntry(t, &old[i]);
				FormHeapFree(old);
			}
		}

		bool Add(TranslationTable& t, const TranslationTableItem& a_item)
		{
			for (int tries = 0; tries < 2; ++tries) {
				const int r = Insert(t, a_item);
				if (r != 0) return true;
				Grow(t);
			}
			return false;
		}

		wchar_t* Cached(const std::wstring& a_text)
		{
			std::wstring buf = a_text;
			wchar_t*     out = nullptr;
			GetCachedString(&out, buf.data());
			return out;
		}

		// 1 ファイルを読んで表に加える。戻り値は加えた数(-1: ファイルが無い)。
		int ParseFile(BSScaleformTranslator* a_tr, const std::string& a_path)
		{
			BSResourceNiBinaryStream stream(a_path.c_str());
			if (!stream.IsValid()) return -1;
			std::vector<unsigned char> raw;
			unsigned char chunk[4096];
			for (;;) {
				const UInt32 n = stream.Read(chunk, sizeof(chunk));
				if (n == 0) break;
				raw.insert(raw.end(), chunk, chunk + n);
				if (n < sizeof(chunk)) break;
			}
			if (raw.size() < 2 || raw[0] != 0xFF || raw[1] != 0xFE) { if (g_log) g_log("TRANSLATIONS %s: not UTF-16LE with BOM", a_path.c_str()); return 0; }
			const std::wstring text(reinterpret_cast<const wchar_t*>(raw.data() + 2), (raw.size() - 2) / 2);

			int added = 0;
			std::size_t pos = 0;
			while (pos < text.size()) {
				auto end = text.find(L'\n', pos);
				if (end == std::wstring::npos) end = text.size();
				std::wstring line = text.substr(pos, end - pos);
				pos = end + 1;
				if (!line.empty() && line.back() == L'\r') line.pop_back();
				if (line.size() < 4 || line[0] != L'$') continue;
				const auto tab = line.rfind(L'\t');
				if (tab == std::wstring::npos || tab < 2) continue;
				TranslationTableItem item{ Cached(line.substr(0, tab)), Cached(line.substr(tab + 1)) };
				if (item.key && item.translation && Add(a_tr->translations, item)) ++added;
			}
			return added;
		}

		std::string Language()
		{
			auto* s = GetINISetting("sLanguage:General");
			return (s && s->GetType() == Setting::kType_String && s->data.s) ? s->data.s : "ENGLISH";
		}

		void Import(GFxLoader* a_loader)
		{
			if (!g_log) return;
			if (!a_loader || !a_loader->stateBag) { g_log("TRANSLATIONS_IMPORTED=FAIL (no state bag)"); return; }
			auto* tr = a_loader->stateBag->GetTranslator();
			if (!tr) { g_log("TRANSLATIONS_IMPORTED=FAIL (no translator)"); return; }

			char local[MAX_PATH]{};
			if (FAILED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local))) { g_log("TRANSLATIONS_IMPORTED=FAIL (no local appdata)"); return; }
			const std::string plugins = std::string(local) + "\\Skyrim\\plugins.txt";
			FILE* f = std::fopen(plugins.c_str(), "r");
			if (!f) { g_log("TRANSLATIONS plugins.txt not found: %s", plugins.c_str()); return; }
			const std::string lang = Language();
			g_log("TRANSLATIONS plugins.txt=%s lang=%s", plugins.c_str(), lang.c_str());

			int files = 0, entries = 0, listed = 0;
			char line[512];
			while (std::fgets(line, sizeof(line), f)) {
				std::string s = line;
				while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
				if (s.empty() || s[0] == '#') continue;  // LE の plugins.txt は、有効なプラグインの名前だけが並ぶ
				++listed;
				const auto dot = s.rfind('.');
				if (dot == std::string::npos) continue;
				const std::string ext = s.substr(dot);
				if (_stricmp(ext.c_str(), ".esm") != 0 && _stricmp(ext.c_str(), ".esp") != 0) continue;
				const std::string path = "Interface\\Translations\\" + s.substr(0, dot) + "_" + lang + ".txt";
				const int n = ParseFile(tr, path);
				if (n >= 0) g_log("TRANSLATIONS %s -> %d entries", path.c_str(), n);
				if (n > 0) { ++files; entries += n; }
			}
			std::fclose(f);
			g_log("TRANSLATIONS_IMPORTED=PASS files=%d entries=%d (plugins listed=%d)", files, entries, listed);
		}

		UInt32 __fastcall CtorHook(void* a_self, void*)
		{
			const UInt32 result = (reinterpret_cast<Dummy*>(a_self)->*MemberFn<UInt32 (Dummy::*)()>(kOriginal))();
			Import(static_cast<GFxLoader*>(a_self));
			return result;
		}
	}

	bool Install(void (*a_log)(const char*, ...))
	{
		g_log = a_log;
		return hook::WriteCall(kHookSite, kOriginal, reinterpret_cast<std::uintptr_t>(&CtorHook), "TRANSLATION_HOOK", a_log);
	}
}
