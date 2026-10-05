// EngineFixes.toml の読み取り(自前)。対応する書式は、Engine Fixes の設定ファイルが使う範囲だけ:
// [セクション]、「キー = 値」(true/false、整数、小数、引用符つきの文字列)、# 以降のコメント。
#include "settings.h"

#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace Settings
{
    namespace detail
    {
        struct Entry
        {
            const char* section;
            const char* key;
            Type        type;
            void*       value;
        };

        // 設定の変数(inline 変数)より先に作られるように、関数の中の static にする。
        static std::vector<Entry>& Registry()
        {
            static std::vector<Entry> registry;
            return registry;
        }

        void Register(const char* a_section, const char* a_key, Type a_type, void* a_value)
        {
            Registry().push_back({ a_section, a_key, a_type, a_value });
        }

        static std::string Trim(const std::string& a_text)
        {
            const auto first = a_text.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) return {};
            const auto last = a_text.find_last_not_of(" \t\r\n");
            return a_text.substr(first, last - first + 1);
        }

        // 引用符の外にある # から後ろを落とす。
        static std::string StripComment(const std::string& a_line)
        {
            char quote = 0;
            for (std::size_t i = 0; i < a_line.size(); ++i) {
                const char c = a_line[i];
                if (quote) {
                    if (c == quote) quote = 0;
                } else if (c == '"' || c == '\'') {
                    quote = c;
                } else if (c == '#') {
                    return a_line.substr(0, i);
                }
            }
            return a_line;
        }

        static std::string Unquote(const std::string& a_text)
        {
            if (a_text.size() >= 2 && (a_text.front() == '"' || a_text.front() == '\'') && a_text.back() == a_text.front())
                return a_text.substr(1, a_text.size() - 2);
            return a_text;
        }

        static void Assign(const Entry& a_entry, const std::string& a_value)
        {
            switch (a_entry.type) {
            case Type::kBool:
                if (a_value == "true") *static_cast<bool*>(a_entry.value) = true;
                else if (a_value == "false") *static_cast<bool*>(a_entry.value) = false;
                break;
            case Type::kI32:
                *static_cast<std::int32_t*>(a_entry.value) = static_cast<std::int32_t>(std::strtol(a_value.c_str(), nullptr, 0));
                break;
            case Type::kU32:
                *static_cast<std::uint32_t*>(a_entry.value) = static_cast<std::uint32_t>(std::strtoul(a_value.c_str(), nullptr, 0));
                break;
            case Type::kF32:
                *static_cast<float*>(a_entry.value) = std::strtof(a_value.c_str(), nullptr);
                break;
            }
        }

        static bool LoadFile(const char* a_path)
        {
            std::ifstream in(a_path);
            if (!in) return false;

            std::string line;
            std::string section;
            bool        first = true;
            while (std::getline(in, line)) {
                if (first) {
                    first = false;
                    if (line.size() >= 3 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);  // UTF-8 の BOM
                }
                line = Trim(StripComment(line));
                if (line.empty()) continue;
                if (line.front() == '[' && line.back() == ']') {
                    section = Trim(line.substr(1, line.size() - 2));
                    continue;
                }
                const auto eq = line.find('=');
                if (eq == std::string::npos) continue;
                const std::string key = Unquote(Trim(line.substr(0, eq)));
                const std::string value = Unquote(Trim(line.substr(eq + 1)));
                for (const auto& entry : Registry()) {
                    if (section == entry.section && key == entry.key) Assign(entry, value);
                }
            }
            return true;
        }
    }

    int Load()
    {
        int loaded = 0;
        if (detail::LoadFile("Data/SKSE/Plugins/EngineFixes.toml")) ++loaded;
        if (detail::LoadFile("Data/SKSE/Plugins/EngineFixesCustom.toml")) ++loaded;
        return loaded;
    }
}
