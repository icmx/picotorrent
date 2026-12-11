#include "formatting.hpp"

#include <Windows.h>

#include <algorithm>

#include <fmt/format.h>
#include <fmt/xchar.h>

#include "translator.hpp"
#include "../core/utils.hpp"

std::wstring pt::UI::FormatFileSize(int64_t bytes)
{
    if (bytes < 1000)
    {
        return fmt::format(i18n("common.format.size_b"), bytes);
    }

    // 0 = KB, 1 = MB, 2 = GB, 3 = TB
    double value = static_cast<double>(bytes) / 1024;
    int unit = 0;

    while (value >= 1000 && unit < 3)
    {
        value /= 1024;
        unit++;
    }

    int decimals = 0;

    if (value < 10)
    {
        decimals = 2;
    }
    else if (value < 100)
    {
        decimals = 1;
    }

    std::wstring number = fmt::format(L"{:.{}f}", value, decimals);

    // e.g. "1,50" in German, regardless of the Windows regional settings
    std::wstring locale = Utils::toStdWString(Translator::GetInstance().GetLocale());
    wchar_t separator[8];

    if (GetLocaleInfoEx(locale.c_str(), LOCALE_SDECIMAL, separator, ARRAYSIZE(separator)) > 0)
    {
        std::replace(number.begin(), number.end(), L'.', separator[0]);
    }

    switch (unit)
    {
    case 0:
        return fmt::format(i18n("common.format.size_kb"), number);
    case 1:
        return fmt::format(i18n("common.format.size_mb"), number);
    case 2:
        return fmt::format(i18n("common.format.size_gb"), number);
    default:
        return fmt::format(i18n("common.format.size_tb"), number);
    }
}
