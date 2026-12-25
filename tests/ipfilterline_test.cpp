#include <doctest/doctest.h>

#include "core/ipfilterline.hpp"

using pt::Core::IPFilterLine;
using pt::Core::IPFilterLineType;
using pt::Core::ParseIPFilterLine;

using Address = std::array<unsigned char, 4>;

namespace
{
void CheckRule(std::string const& line, Address first, Address last, bool blocked)
{
    CAPTURE(line);

    IPFilterLine parsed = ParseIPFilterLine(line);

    REQUIRE(parsed.type == IPFilterLineType::Rule);
    CHECK(parsed.first == first);
    CHECK(parsed.last == last);
    CHECK(parsed.blocked == blocked);
}

void CheckType(std::string const& line, IPFilterLineType type)
{
    CAPTURE(line);
    CHECK(ParseIPFilterLine(line).type == type);
}
}

TEST_CASE("rules")
{
    CheckRule("001.009.096.105 - 001.009.102.251 , 000 , Some org", {1, 9, 96, 105}, {1, 9, 102, 251}, true);
    CheckRule("1.2.3.4-1.2.3.5,127,x", {1, 2, 3, 4}, {1, 2, 3, 5}, true);
    CheckRule("1.2.3.4 - 1.2.3.5 , 128 , x", {1, 2, 3, 4}, {1, 2, 3, 5}, false);
    CheckRule("1.2.3.4 - 1.2.3.5 , 100", {1, 2, 3, 4}, {1, 2, 3, 5}, true);
    CheckRule("0.0.0.0 - 255.255.255.255 , 0 , x", {0, 0, 0, 0}, {255, 255, 255, 255}, true);
    CheckRule("1.2.3.4 - 1.2.3.4 , 0 , x", {1, 2, 3, 4}, {1, 2, 3, 4}, true);
}

TEST_CASE("a line ending with CR is the same rule")
{
    CheckRule("001.009.096.105 - 001.009.102.251 , 000 , Some org\r", {1, 9, 96, 105}, {1, 9, 102, 251}, true);
}

TEST_CASE("empty lines and comments are ignored")
{
    CheckType("", IPFilterLineType::Ignored);
    CheckType("# comment", IPFilterLineType::Ignored);
    CheckType("// comment", IPFilterLineType::Ignored);
}

TEST_CASE("malformed lines")
{
    CheckType("1.2.3 - 1.2.3.4 , 0 , x", IPFilterLineType::Malformed);
    CheckType("1.2.3.4.5 - 1.2.3.6 , 0 , x", IPFilterLineType::Malformed);
    CheckType("1.2.3.256 - 1.2.3.4 , 0 , x", IPFilterLineType::Malformed);
    CheckType("1..3.4 - 1.2.3.4 , 0 , x", IPFilterLineType::Malformed);
    CheckType("1.2.3.4 - 1.2.3.5", IPFilterLineType::Malformed);
    CheckType("hello", IPFilterLineType::Malformed);
}

TEST_CASE("a range that ends before it starts is malformed")
{
    CheckType("1.2.3.5 - 1.2.3.4 , 0 , x", IPFilterLineType::Malformed);
    CheckType("200.0.0.0 - 1.255.255.255 , 0 , x", IPFilterLineType::Malformed);
}

TEST_CASE("an oversized level does not throw and is not blocked")
{
    IPFilterLine parsed{};

    REQUIRE_NOTHROW(parsed = ParseIPFilterLine("1.2.3.4 - 1.2.3.5 , 99999999999 , x"));
    CHECK(parsed.type == IPFilterLineType::Rule);
    CHECK_FALSE(parsed.blocked);
}
