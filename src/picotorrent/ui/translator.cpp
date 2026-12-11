#include "translator.hpp"

#include <sstream>

#include <boost/log/trivial.hpp>
#include <nlohmann/json.hpp>

#include "../core/utils.hpp"

using json = nlohmann::json;
using pt::UI::Translator;

namespace
{
// rc stores resource names uppercased (SR-LATN-RS), so restore the usual
// locale casing: language lowercase, script title case, region uppercase
std::string RestoreLocaleCase(std::string const& name)
{
    std::istringstream parts(name);
    std::string part;
    std::string result;

    while (std::getline(parts, part, '-'))
    {
        for (char& c : part)
        {
            c = static_cast<char>(tolower(c));
        }

        bool isLanguage = result.empty();

        if (!isLanguage && part.size() == 4)
        {
            // script, e.g. Latn
            part[0] = static_cast<char>(toupper(part[0]));
        }
        else if (!isLanguage)
        {
            // region, e.g. RS
            for (char& c : part)
            {
                c = static_cast<char>(toupper(c));
            }
        }

        if (!isLanguage)
        {
            result += '-';
        }
        result += part;
    }

    return result;
}
}

Translator::Translator()
    : m_selectedLocale("en")
{
}

Translator& Translator::GetInstance()
{
    static Translator translator;
    return translator;
}

std::string Translator::GetLocale()
{
    return m_selectedLocale;
}

void Translator::LoadEmbedded(HINSTANCE hInstance)
{
    EnumResourceNames(
        hInstance,
        TEXT("LANGFILE"),
        &Translator::EnumLanguageFiles,
        reinterpret_cast<LONG_PTR>(this));

    BOOST_LOG_TRIVIAL(info) << "Loaded " << m_languages.size() << " embedded translations";
}

BOOL CALLBACK Translator::EnumLanguageFiles(HMODULE hModule, LPCTSTR lpszType, LPTSTR lpszName, LONG_PTR lParam)
{
    if (IS_INTRESOURCE(lpszName))
    {
        return TRUE;
    }

    Translator* tr = reinterpret_cast<Translator*>(lParam);

    std::string loc = RestoreLocaleCase(Utils::toStdString(lpszName));

    HRSRC rc = FindResource(hModule, lpszName, lpszType);
    HGLOBAL data = LoadResource(hModule, rc);
    const char* buffer = static_cast<const char*>(LockResource(data));
    DWORD size = SizeofResource(hModule, rc);

    json j = json::parse(buffer, buffer + size, nullptr, false);

    if (j.is_discarded() || !j.is_object())
    {
        BOOST_LOG_TRIVIAL(error) << "Failed to parse embedded translations for " << loc;
        return TRUE;
    }

    Language l;
    l.locale = loc;

    TCHAR localeNameBuffer[1024];

    int res = GetLocaleInfoEx(
        Utils::toStdWString(l.locale).c_str(),
        LOCALE_SLOCALIZEDLANGUAGENAME,
        localeNameBuffer,
        ARRAYSIZE(localeNameBuffer));

    if (res > 0)
    {
        l.name = std::wstring(localeNameBuffer, res);
    }
    else
    {
        BOOST_LOG_TRIVIAL(error) << "GetLocaleInfoEx returned " << res << " for " << l.locale;
    }

    for (auto const& item : j.items())
    {
        if (!item.value().is_string())
        {
            continue;
        }
        l.translations.insert({item.key(), Utils::toStdWString(item.value().get<std::string>())});
    }

    tr->m_languages.insert({loc, l});

    return TRUE;
}

std::vector<Translator::Language> Translator::Languages()
{
    std::vector<Language> result;

    for (auto& p : m_languages)
    {
        result.push_back(p.second);
    }

    std::sort(
        result.begin(),
        result.end(),
        [](Language const& lhs, Language const& rhs) {
            return lhs.name < rhs.name;
        });

    return result;
}

std::wstring Translator::Translate(std::string const& key)
{
    // Try to find the language we have selected
    auto lang = m_languages.find(m_selectedLocale);

    // Didn't find our selected language, try with 'en' instead
    if (lang == m_languages.end())
    {
        lang = m_languages.find("en-US");
    }

    // Didn't find 'en', return the key
    if (lang == m_languages.end())
    {
        return Utils::toStdWString(key);
    }

    auto translation = lang->second.translations.find(key);

    if (translation == lang->second.translations.end())
    {
        auto en = lang = m_languages.find("en-US");
        if (en == m_languages.end())
        {
            return Utils::toStdWString(key);
        }

        auto enTranslation = en->second.translations.find(key);

        if (enTranslation != en->second.translations.end())
        {
            return enTranslation->second;
        }

        return Utils::toStdWString(key);
    }

    return translation->second;
}

void Translator::SetLocale(std::string const& locale)
{
    // a locale can be en-SV (english language but swedish format on dates etc)
    // in this case, we want to use the 'en' translations. check if we have an
    // exact match, otherwise remove the -SV part and check again

    if (m_languages.find(locale) == m_languages.end())
    {
        std::string tmpLocale = locale;

        if (locale.find_first_of('-') != std::string::npos)
        {
            tmpLocale = locale.substr(0, locale.find_first_of('-'));
        }

        if (m_languages.find(tmpLocale) != m_languages.end())
        {
            BOOST_LOG_TRIVIAL(info) << "Adjusting locale from " << locale << " to " << tmpLocale << " in order to match available language";
            m_selectedLocale = tmpLocale;
        }
        else
        {
            // loop through and see if we have other locales which might match. take first
            for (auto const& lang : m_languages)
            {
                if (lang.first.size() >= tmpLocale.size() && lang.first.substr(0, tmpLocale.size()) == tmpLocale)
                {
                    // we found a match on language with a different culture... use it
                    BOOST_LOG_TRIVIAL(info) << "Adjusting locale from " << locale << " to " << lang.first << " after substring matching";
                    m_selectedLocale = lang.first;
                }
            }
        }
    }
    else
    {
        m_selectedLocale = locale;
    }
}
