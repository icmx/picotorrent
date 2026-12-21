#include "version.hpp"

#include <cstdio>

bool pt::Core::ParseVersion(std::string const& text, std::array<int, 3>& result)
{
    char rest = 0;
    return sscanf_s(text.c_str(), "%d.%d.%d%c", &result[0], &result[1], &result[2], &rest, 1) == 3;
}
