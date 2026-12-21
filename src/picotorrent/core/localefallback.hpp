#pragma once

#include <string>
#include <vector>

namespace pt
{
namespace Core
{
    // rc stores resource names uppercased (SR-LATN-RS), so restore the usual
    // locale casing: language lowercase, script title case, region uppercase
    std::string RestoreLocaleCase(std::string const& name);

    // Picks the locale to use from the available ones, en-US if none fits
    std::string FindFallbackLocale(std::string const& locale, std::vector<std::string> const& available);
}
}
