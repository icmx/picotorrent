#include "formatting.hpp"

#include <Windows.h>

#include <algorithm>
#include <cmath>

#include <fmt/format.h>
#include <fmt/xchar.h>

#include "translator.hpp"
#include "../core/utils.hpp"

namespace
{
// e.g. 1.23, 12.3, 123
int GetDecimals(double value)
{
    if (value < 10)
    {
        return 2;
    }

    if (value < 100)
    {
        return 1;
    }

    return 0;
}

double RoundTo(double value, int decimals)
{
    double scale = std::pow(10.0, decimals);
    return std::round(value * scale) / scale;
}
}

std::wstring pt::UI::FormatFileSize(int64_t bytes)
{
    if (bytes < 1000)
    {
        return fmt::format(i18n("common.format.size_b"), bytes);
    }

    // 0 = KB, 1 = MB, 2 = GB, 3 = TB
    double value = static_cast<double>(bytes) / 1024;
    int unit = 0;

    // round before choosing the unit and the decimals, otherwise
    // 999.5 KB shows as "1000 KB" and 9.995 KB as "10.00 KB"
    double rounded = RoundTo(value, GetDecimals(value));

    while (rounded >= 1000 && unit < 3)
    {
        value /= 1024;
        unit++;
        rounded = RoundTo(value, GetDecimals(value));
    }

    std::wstring number = fmt::format(L"{:.{}f}", rounded, GetDecimals(rounded));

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
