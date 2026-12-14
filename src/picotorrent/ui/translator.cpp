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

// e.g. zh-SG -> zh-Hans, pt-BR -> pt, empty if Windows does not know it
std::string GetParentLocale(std::string const& locale)
{
    wchar_t parent[LOCALE_NAME_MAX_LENGTH];

    if (GetLocaleInfoEx(pt::Utils::toStdWString(locale).c_str(), LOCALE_SPARENT, parent, ARRAYSIZE(parent)) > 0)
    {
        return pt::Utils::toStdString(parent);
    }

    return "";
}

std::string GetLanguage(std::string const& locale)
{
    return locale.substr(0, locale.find('-'));
}

// fallbacks Windows locale data cannot give: Portuguese outside Brazil
// follows pt-PT, Nynorsk readers read Bokmal
std::map<std::string, std::string> const PREFERRED_LOCALES = {
    {"nn", "nb-NO"},
    {"pt", "pt-PT"},
};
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
    // a locale can be en-SE (english language but swedish format on dates etc)
    // or zh-SG (simplified chinese in singapore). take an exact match, then
    // the preferred locale of the language, then the first language with the
    // same parent (zh-SG and zh-CN are both zh-Hans), then the first one with
    // the same language, then en-US

    if (m_languages.find(locale) != m_languages.end())
    {
        m_selectedLocale = locale;
        return;
    }

    auto preferred = PREFERRED_LOCALES.find(GetLanguage(locale));

    if (preferred != PREFERRED_LOCALES.end() && m_languages.find(preferred->second) != m_languages.end())
    {
        BOOST_LOG_TRIVIAL(info) << "Adjusting locale from " << locale << " to " << preferred->second << " as preferred for the language";
        m_selectedLocale = preferred->second;
        return;
    }

    std::string parent = GetParentLocale(locale);

    for (auto const& lang : m_languages)
    {
        if (!parent.empty() && GetParentLocale(lang.first) == parent)
        {
            BOOST_LOG_TRIVIAL(info) << "Adjusting locale from " << locale << " to " << lang.first << " with the same parent " << parent;
            m_selectedLocale = lang.first;
            return;
        }
    }

    for (auto const& lang : m_languages)
    {
        if (GetLanguage(lang.first) == GetLanguage(locale))
        {
            BOOST_LOG_TRIVIAL(info) << "Adjusting locale from " << locale << " to " << lang.first << " with the same language";
            m_selectedLocale = lang.first;
            return;
        }
    }

    BOOST_LOG_TRIVIAL(info) << "No translation for locale " << locale << ", using en-US";
    m_selectedLocale = "en-US";
}
