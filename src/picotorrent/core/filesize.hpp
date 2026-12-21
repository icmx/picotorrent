#pragma once

#include <cstdint>
#include <string>

namespace pt
{
namespace Core
{
    enum class FileSizeUnit
    {
        B,
        KB,
        MB,
        GB,
        TB
    };

    struct FileSize
    {
        FileSizeUnit unit;
        std::string number;
    };

    // Rounds a size like Explorer does (base 1024, at most three digits),
    // the number uses "." as the decimal separator
    FileSize RoundFileSize(int64_t bytes);
}
}
