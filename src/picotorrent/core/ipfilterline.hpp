#pragma once

#include <array>
#include <string>

namespace pt
{
namespace Core
{
    enum class IPFilterLineType
    {
        Rule,
        Ignored,
        Malformed
    };

    struct IPFilterLine
    {
        IPFilterLineType type;
        std::array<unsigned char, 4> first;
        std::array<unsigned char, 4> last;
        bool blocked;
    };

    // Parses an eMule ipfilter.dat line: "first - last , level , description"
    IPFilterLine ParseIPFilterLine(std::string line);
}
}
