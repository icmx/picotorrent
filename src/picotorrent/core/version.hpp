#pragma once

#include <array>
#include <string>

namespace pt
{
namespace Core
{
    // Accepts "x.y.z" only
    bool ParseVersion(std::string const& text, std::array<int, 3>& result);
}
}
