#pragma once

#include <Windows.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#define i18n(key) pt::UI::Translator::GetInstance().Translate(key)

namespace pt
{
namespace UI
{
    class Translator
    {
    public:
        struct Language
        {
            std::string locale;
            std::wstring name;
            std::map<std::string, std::wstring> translations;
        };

        static Translator& GetInstance();

        Translator(Translator const&) = delete;
        void operator=(Translator const&) = delete;

        std::string GetLocale();
        std::vector<Language> Languages();
        void LoadEmbedded(HINSTANCE hInstance);
        void SetLocale(std::string const& localeName);
        std::wstring Translate(std::string const& key);

    private:
        Translator();

        static BOOL CALLBACK EnumLanguageFiles(HMODULE hModule, LPCTSTR lpszType, LPTSTR lpszName, LONG_PTR lParam);

        std::string m_selectedLocale;
        std::map<std::string, Language> m_languages;
    };
}
}
