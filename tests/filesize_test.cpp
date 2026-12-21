#include <doctest/doctest.h>

#include <clocale>

#include "core/filesize.hpp"

using pt::Core::FileSizeUnit;
using pt::Core::RoundFileSize;

namespace
{
void Check(int64_t bytes, char const* number, FileSizeUnit unit)
{
    CAPTURE(bytes);

    pt::Core::FileSize size = RoundFileSize(bytes);

    CHECK(size.number == number);
    CHECK(size.unit == unit);
}
}

TEST_CASE("sizes below 1000 bytes are whole bytes")
{
    Check(0, "0", FileSizeUnit::B);
    Check(999, "999", FileSizeUnit::B);
}

TEST_CASE("sizes round to three significant digits")
{
    Check(1000, "0.98", FileSizeUnit::KB);
    Check(1023, "1.00", FileSizeUnit::KB);
    Check(1024, "1.00", FileSizeUnit::KB);
    Check(1536, "1.50", FileSizeUnit::KB);
    Check(10235, "10.0", FileSizeUnit::KB);
    Check(102349, "100", FileSizeUnit::KB);
    Check(1023487, "999", FileSizeUnit::KB);
}

TEST_CASE("sizes that round to 1000 move to the next unit")
{
    Check(1023488, "0.98", FileSizeUnit::MB);
    Check(1048576, "1.00", FileSizeUnit::MB);
    Check(1073741824, "1.00", FileSizeUnit::GB);
    Check(1099511627776, "1.00", FileSizeUnit::TB);
}

TEST_CASE("TB is the last unit")
{
    Check(1125899906842624, "1024", FileSizeUnit::TB);
}

TEST_CASE("the number uses a dot whatever the C locale is")
{
    REQUIRE(std::setlocale(LC_ALL, "de-DE") != nullptr);

    Check(1536, "1.50", FileSizeUnit::KB);

    std::setlocale(LC_ALL, "C");
}
