#include <doctest/doctest.h>

#include "core/version.hpp"

using pt::Core::ParseVersion;

using Version = std::array<int, 3>;

namespace
{
Version Parse(std::string const& text)
{
    Version result{};
    REQUIRE(ParseVersion(text, result));
    return result;
}

void CheckRejected(std::string const& text)
{
    CAPTURE(text);

    Version result{};
    CHECK_FALSE(ParseVersion(text, result));
}
}

TEST_CASE("x.y.z is parsed")
{
    CHECK(Parse("0.26.0") == Version{0, 26, 0});
    CHECK(Parse("10.0.3") == Version{10, 0, 3});
}

TEST_CASE("anything else is rejected")
{
    CheckRejected("0.26");
    CheckRejected("0.26.0.1");
    CheckRejected("0.26.0-beta");
    CheckRejected("v0.26.0");
    CheckRejected("0.26.0 ");
    CheckRejected("");
}

TEST_CASE("versions compare by numbers")
{
    // the update checker compares parsed versions this way
    CHECK(Parse("0.100.0") > Parse("0.26.0"));
    CHECK(Parse("1.0.0") > Parse("0.99.99"));
    CHECK_FALSE(Parse("0.26.0") > Parse("0.26.0"));
}
