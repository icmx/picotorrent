#pragma once

#include <cstdint>
#include <string>

namespace pt
{
namespace UI
{
    // Shown instead of a value that is missing or unknown
    inline constexpr const wchar_t* EmptyLabel = L"-";

    // Formats a size like Explorer does (base 1024, at most three digits),
    // with units and decimal separator of the app language
    std::wstring FormatFileSize(int64_t bytes);

    // Joins the v1 and v2 info hashes of a torrent into "v1 v2", a missing hash
    // is left out
    std::wstring FormatInfoHashes(std::string const& v1, std::string const& v2);
}
}
