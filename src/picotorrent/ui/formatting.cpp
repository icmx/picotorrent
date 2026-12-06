#include "formatting.hpp"

#include <Windows.h>

#include <algorithm>
#include <iterator>

#include <fmt/format.h>
#include <fmt/xchar.h>

#include "translator.hpp"
#include "../core/utils.hpp"

std::wstring pt::UI::FormatFileSize(int64_t bytes)
{
    static const char* units[] =
    {
        "kilobytes_format",
        "megabytes_format",
        "gigabytes_format",
        "terabytes_format",
    };

    if (bytes < 1000)
    {
        return fmt::format(i18n("bytes_format"), bytes);
    }

    double value = static_cast<double>(bytes) / 1024;
    size_t unit = 0;

    while (value >= 1000 && unit < std::size(units) - 1)
    {
        value /= 1024;
        unit++;
    }

    int decimals = 0;

    if (value < 10) { decimals = 2; }
    else if (value < 100) { decimals = 1; }

    std::wstring number = fmt::format(L"{:.{}f}", value, decimals);

    // e.g. "1,50" in German, regardless of the Windows regional settings
    std::wstring locale = Utils::toStdWString(Translator::GetInstance().GetLocale());
    wchar_t separator[8];

    if (GetLocaleInfoEx(locale.c_str(), LOCALE_SDECIMAL, separator, ARRAYSIZE(separator)) > 0)
    {
        std::replace(number.begin(), number.end(), L'.', separator[0]);
    }

    return fmt::format(i18n(units[unit]), number);
}
