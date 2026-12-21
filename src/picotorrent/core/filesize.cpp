#include "filesize.hpp"

#include <charconv>
#include <cmath>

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

pt::Core::FileSize pt::Core::RoundFileSize(int64_t bytes)
{
    if (bytes < 1000)
    {
        return {FileSizeUnit::B, std::to_string(bytes)};
    }

    FileSizeUnit const units[] = {FileSizeUnit::KB, FileSizeUnit::MB, FileSizeUnit::GB, FileSizeUnit::TB};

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

    // to_chars ignores the C locale, so the separator is always "."
    char number[32];
    char* end = std::to_chars(number, number + sizeof(number), rounded, std::chars_format::fixed, GetDecimals(rounded)).ptr;

    return {units[unit], std::string(number, end)};
}
