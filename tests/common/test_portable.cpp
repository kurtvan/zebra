// The portability helpers (src/common/Portable.hpp): a local time that agrees with the system's, and
// the process id.

#include "common/Portable.hpp"

#include <catch2/catch_test_macros.hpp>

#include <ctime>

TEST_CASE("LocalTime gives the same as the system's localtime")
{
    const std::time_t seconds = 1'700'000'000; // a known moment
    const std::tm local = gv::LocalTime(seconds);
    const std::tm* expected = std::localtime(&seconds);
    REQUIRE(expected != nullptr);

    CHECK(local.tm_year == expected->tm_year);
    CHECK(local.tm_mon == expected->tm_mon);
    CHECK(local.tm_mday == expected->tm_mday);
    CHECK(local.tm_hour == expected->tm_hour);
    CHECK(local.tm_min == expected->tm_min);
    CHECK(local.tm_sec == expected->tm_sec);
}

TEST_CASE("ProcessId is above zero")
{
    CHECK(gv::ProcessId() > 0);
}
