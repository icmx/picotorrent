#pragma once

#include <cstdint>
#include <string>

namespace pt
{
namespace UI
{
    // Formats a size like Explorer does (base 1024, at most three digits),
    // with units and decimal separator of the app language
    std::wstring FormatFileSize(int64_t bytes);
}
}
