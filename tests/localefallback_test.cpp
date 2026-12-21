#include <doctest/doctest.h>

#include <algorithm>

#include "core/localefallback.hpp"

using pt::Core::FindFallbackLocale;
using pt::Core::RestoreLocaleCase;

namespace
{
std::vector<std::string> const AVAILABLE = {
    "de-DE",
    "en-US",
    "nb-NO",
    "pt-BR",
    "pt-PT",
    "sr-Latn-RS",
    "zh-CN",
    "zh-TW",
};

void Check(std::string const& locale, std::string const& expected, std::vector<std::string> const& available = AVAILABLE)
{
    CAPTURE(locale);
    CHECK(FindFallbackLocale(locale, available) == expected);
}
}

TEST_CASE("an available locale is used as is")
{
    Check("de-DE", "de-DE");
    Check("pt-BR", "pt-BR");
}

TEST_CASE("the preferred locale of the language comes next")
{
    Check("pt-AO", "pt-PT");
    Check("nn-NO", "nb-NO");
}

TEST_CASE("then a locale with the same parent")
{
    Check("zh-SG", "zh-CN");
    Check("zh-HK", "zh-TW");
}

TEST_CASE("then a locale with the same language")
{
    Check("en-GB", "en-US");
    Check("de-AT", "de-DE");
    Check("sr-Cyrl-RS", "sr-Latn-RS");

    std::vector<std::string> withoutPortugal = AVAILABLE;
    withoutPortugal.erase(std::find(withoutPortugal.begin(), withoutPortugal.end(), "pt-PT"));

    Check("pt-AO", "pt-BR", withoutPortugal);
}

TEST_CASE("en-US when nothing fits")
{
    Check("xx-YY", "en-US");
}

TEST_CASE("resource names get the usual locale case")
{
    CHECK(RestoreLocaleCase("EN-US") == "en-US");
    CHECK(RestoreLocaleCase("SR-LATN-RS") == "sr-Latn-RS");
    CHECK(RestoreLocaleCase("AZ-LATN-AZ") == "az-Latn-AZ");
}
