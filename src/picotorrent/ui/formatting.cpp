#include "formatting.hpp"

#include <Windows.h>

#include <algorithm>

#include <fmt/format.h>
#include <fmt/xchar.h>

#include "translator.hpp"
#include "../core/filesize.hpp"
#include "../core/utils.hpp"

std::wstring pt::UI::FormatFileSize(int64_t bytes)
{
    Core::FileSize size = Core::RoundFileSize(bytes);
    std::wstring number(size.number.begin(), size.number.end());

    if (size.unit == Core::FileSizeUnit::B)
    {
        return fmt::format(i18n("common.format.size_b"), number);
    }

    // e.g. "1,50" in German, regardless of the Windows regional settings
    std::wstring locale = Utils::toStdWString(Translator::GetInstance().GetLocale());
    wchar_t separator[8];

    if (GetLocaleInfoEx(locale.c_str(), LOCALE_SDECIMAL, separator, ARRAYSIZE(separator)) > 0)
    {
        std::replace(number.begin(), number.end(), L'.', separator[0]);
    }

    switch (size.unit)
    {
    case Core::FileSizeUnit::KB:
        return fmt::format(i18n("common.format.size_kb"), number);
    case Core::FileSizeUnit::MB:
        return fmt::format(i18n("common.format.size_mb"), number);
    case Core::FileSizeUnit::GB:
        return fmt::format(i18n("common.format.size_gb"), number);
    default:
        return fmt::format(i18n("common.format.size_tb"), number);
    }
}

std::wstring pt::UI::FormatInfoHashes(std::string const& v1, std::string const& v2)
{
    if (v1.empty() || v2.empty())
    {
        return Utils::toStdWString(v1 + v2);
    }

    return Utils::toStdWString(v1 + " " + v2);
}
