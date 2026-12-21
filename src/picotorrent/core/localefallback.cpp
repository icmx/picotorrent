#include "localefallback.hpp"

#include <Windows.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <sstream>

namespace
{
// e.g. zh-SG -> zh-Hans, pt-BR -> pt, empty if Windows does not know it.
// Locale names are ASCII, so they widen and narrow char by char
std::string GetParentLocale(std::string const& locale)
{
    std::wstring name(locale.begin(), locale.end());
    wchar_t parent[LOCALE_NAME_MAX_LENGTH];

    if (GetLocaleInfoEx(name.c_str(), LOCALE_SPARENT, parent, ARRAYSIZE(parent)) > 0)
    {
        std::string result;

        for (wchar_t const* c = parent; *c != L'\0'; c++)
        {
            result += static_cast<char>(*c);
        }

        return result;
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

std::string pt::Core::RestoreLocaleCase(std::string const& name)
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

std::string pt::Core::FindFallbackLocale(std::string const& locale, std::vector<std::string> const& available)
{
    // a locale can be en-SE (english language but swedish format on dates etc)
    // or zh-SG (simplified chinese in singapore). take an exact match, then
    // the preferred locale of the language, then the first language with the
    // same parent (zh-SG and zh-CN are both zh-Hans), then the first one with
    // the same language, then en-US

    auto isAvailable = [&available](std::string const& name) {
        return std::find(available.begin(), available.end(), name) != available.end();
    };

    if (isAvailable(locale))
    {
        return locale;
    }

    auto preferred = PREFERRED_LOCALES.find(GetLanguage(locale));

    if (preferred != PREFERRED_LOCALES.end() && isAvailable(preferred->second))
    {
        return preferred->second;
    }

    std::string parent = GetParentLocale(locale);

    for (auto const& name : available)
    {
        if (!parent.empty() && GetParentLocale(name) == parent)
        {
            return name;
        }
    }

    for (auto const& name : available)
    {
        if (GetLanguage(name) == GetLanguage(locale))
        {
            return name;
        }
    }

    return "en-US";
}
