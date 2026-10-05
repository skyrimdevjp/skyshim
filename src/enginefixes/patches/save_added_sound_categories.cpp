#include "save_added_sound_categories.h"

#include <fstream>
#include <map>

namespace Patches::SaveAddedSoundCategories
{
    namespace detail
    {
        // Skyshim: 元は SimpleIni(CSimpleIniA)を使う。ここで使う 4 つの関数だけを、同じ書式(「[セクション]」と「キー = 値」、
        // 名前は大文字小文字を区別しない、値は %f)で持つ。
        class IniStore
        {
        public:
            void SetDoubleValue(const char* a_section, const char* a_key, double a_value)
            {
                _sections[a_section ? a_section : ""][a_key ? a_key : ""] = a_value;
            }

            [[nodiscard]] double GetDoubleValue(const char* a_section, const char* a_key, double a_default) const
            {
                const auto section = _sections.find(a_section ? a_section : "");
                if (section == _sections.end()) return a_default;
                const auto key = section->second.find(a_key ? a_key : "");
                return key == section->second.end() ? a_default : key->second;
            }

            int LoadFile(const char* a_path)
            {
                std::ifstream in(a_path);
                if (!in) return -1;
                std::string line;
                std::string section;
                while (std::getline(in, line)) {
                    const auto first = line.find_first_not_of(" \t\r\n");
                    if (first == std::string::npos) continue;
                    const auto last = line.find_last_not_of(" \t\r\n");
                    line = line.substr(first, last - first + 1);
                    if (line.front() == ';' || line.front() == '#') continue;
                    if (line.front() == '[' && line.back() == ']') {
                        section = line.substr(1, line.size() - 2);
                        continue;
                    }
                    const auto eq = line.find('=');
                    if (eq == std::string::npos) continue;
                    auto       key = line.substr(0, eq);
                    const auto keyEnd = key.find_last_not_of(" \t");
                    if (keyEnd == std::string::npos) continue;
                    key.resize(keyEnd + 1);
                    char*        end = nullptr;
                    const auto   text = line.substr(eq + 1);
                    const double value = std::strtod(text.c_str(), &end);
                    if (end == text.c_str()) continue;
                    _sections[section][key] = value;
                }
                return 0;
            }

            int SaveFile(const char* a_path) const
            {
                std::ofstream out(a_path, std::ios::trunc);
                if (!out) return -1;
                bool firstSection = true;
                for (const auto& [section, keys] : _sections) {
                    if (!firstSection) out << "\n";
                    firstSection = false;
                    out << "[" << section << "]\n";
                    for (const auto& [key, value] : keys) {
                        char text[64];
                        sprintf_s(text, "%f", value);
                        out << key << " = " << text << "\n";
                    }
                }
                return out.good() ? 0 : -1;
            }

        private:
            struct NoCase
            {
                bool operator()(const std::string& a_lhs, const std::string& a_rhs) const { return _stricmp(a_lhs.c_str(), a_rhs.c_str()) < 0; }
            };

            std::map<std::string, std::map<std::string, double, NoCase>, NoCase> _sections;
        };

        IniStore& get_store()
        {
            static IniStore store;
            return store;
        }

        bool INIPrefSettingCollection_Unlock(RE::INIPrefSettingCollection* a_self)
        {
            if (const auto dataHandler = RE::TESDataHandler::GetSingleton()) {
                auto& store = get_store();

                for (const auto& soundCategory : dataHandler->GetFormArray<RE::BGSSoundCategory>()) {
                    if (soundCategory->IsMenuCategory()) {
                        auto fullName = soundCategory->GetFullName();
                        fullName = fullName ? fullName : "";
                        logger::trace("processing {}"sv, fullName);
                        logger::trace("menu flag set, saving"sv);
                        auto localFormID = soundCategory->formID & 0x00FFFFFF;
                        // esl
                        if ((soundCategory->formID & 0xFF000000) == 0xFE000000) {
                            localFormID = localFormID & 0x00000FFF;
                        }
                        const auto srcFile = soundCategory->GetDescriptionOwnerFile();
                        logger::trace("plugin: {} form id: {:08X} volume: {}"sv, srcFile->fileName, localFormID, soundCategory->volumeMult);

                        char localFormIDHex[] = "DEADBEEF";
                        sprintf_s(localFormIDHex, std::extent_v<decltype(localFormIDHex)>, "%08X", localFormID);

                        store.SetDoubleValue(srcFile->fileName, localFormIDHex, soundCategory->volumeMult);
                    }
                }

                auto ret = store.SaveFile(FILE_NAME.data());

                if (ret < 0) {
                    logger::trace("warning: unable to save SNCT ini");
                } else
                    logger::trace("saved SNCT volumes to ini");
            }
            return g_hk_INIPrefSettingCollection_Unlock.call<bool>(a_self);
        }

        void LoadVolumes()
        {
            logger::trace("loading SNCT volumes");

            const auto dataHandler = RE::TESDataHandler::GetSingleton();

            if (dataHandler) {
                auto& store = get_store();
                auto  ret = store.LoadFile(FILE_NAME.data());
                if (ret < 0) {
                    logger::error("unable to load SNCT volume ini");
                    return;
                }

                for (auto& soundCategory : dataHandler->GetFormArray<RE::BGSSoundCategory>()) {
                    auto localFormID = soundCategory->formID & 0x00FFFFFF;
                    // esl
                    if ((soundCategory->formID & 0xFF000000) == 0xFE000000) {
                        localFormID = localFormID & 0x00000FFF;
                    }
                    char localFormIDHex[] = "DEADBEEF";
                    sprintf_s(localFormIDHex, std::extent_v<decltype(localFormIDHex)>, "%08X", localFormID);

                    auto srcFile = soundCategory->GetDescriptionOwnerFile();
                    auto vol = store.GetDoubleValue(srcFile->fileName, localFormIDHex, DBL_MAX);

                    if (vol != DBL_MAX) {
                        logger::trace("setting volume for formid {:08X} to {}"sv, soundCategory->formID, vol);
                        soundCategory->SetCategoryVolume(static_cast<float>(vol));
                    }
                }
            }
        }
    }

    void LoadVolumes() { detail::LoadVolumes(); }
}