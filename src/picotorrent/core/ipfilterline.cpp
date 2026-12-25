#include "ipfilterline.hpp"

#include <charconv>
#include <regex>
#include <system_error>

namespace
{
bool ParseIPv4Address(std::string const& input, std::array<unsigned char, 4>& output)
{
    // make 001.002.123.020 -> 1.2.123.20
    // exactly four parts, each 0-255, otherwise the line is skipped

    std::array<unsigned char, 4> bytes{};
    size_t off = 0;

    for (size_t i = 0; i < bytes.size(); i++)
    {
        size_t pos = input.find('.', off);
        bool last = i == bytes.size() - 1;

        // the last part runs to the end, the others end at a dot
        if (last != (pos == std::string::npos))
        {
            return false;
        }

        std::string part = input.substr(off, last ? std::string::npos : pos - off);

        if (part.empty() || part.size() > 3 || part.find_first_not_of("0123456789") != std::string::npos)
        {
            return false;
        }

        int value = std::stoi(part);

        if (value > 255)
        {
            return false;
        }

        bytes[i] = static_cast<unsigned char>(value);
        off = pos + 1;
    }

    output = bytes;

    return true;
}
}

pt::Core::IPFilterLine pt::Core::ParseIPFilterLine(std::string line)
{
    static std::regex const filter("([\\d|\\.]+)\\s*-\\s*([\\d|\\.]+)\\s*,\\s*([\\d]+).*",
                                   std::regex_constants::ECMAScript | std::regex_constants::icase);

    IPFilterLine result{IPFilterLineType::Malformed, {}, {}, false};

    if (!line.empty() && line.back() == '\r')
    {
        line.pop_back();
    }

    // empty lines and comments are not rules
    if (line.empty() || line[0] == '#' || line.rfind("//", 0) == 0)
    {
        result.type = IPFilterLineType::Ignored;
        return result;
    }

    std::smatch m;

    bool parsed = std::regex_match(line, m, filter) && ParseIPv4Address(m[1], result.first) && ParseIPv4Address(m[2], result.last);

    if (parsed && result.first <= result.last)
    {
        std::string level = m[3];
        int value = 0;

        // the level is all digits, so the only error is a value above int,
        // which is above 127 too
        std::errc error = std::from_chars(level.data(), level.data() + level.size(), value).ec;

        result.type = IPFilterLineType::Rule;
        result.blocked = error == std::errc() && value <= 127;
    }

    return result;
}
