#include "position_offset.hh"
#include "test.hh"

TEST_SUITE_BEGIN("position_offset");

TEST_CASE("the offset between positions is in meters")
{
    constexpr GpsPosition kFrom {.latitude = 60, .longitude = 18};

    CHECK(MetersBetween(kFrom, kFrom) == 0);

    const auto north = OffsetBetween(kFrom, {.latitude = 60.01f, .longitude = 18});
    CHECK(north.north == doctest::Approx(1112).epsilon(0.001));
    CHECK(north.east == 0);

    // Half as long at 60 degrees
    const auto west = OffsetBetween(kFrom, {.latitude = 60, .longitude = 17.99f});
    CHECK(west.north == 0);
    CHECK(west.east == doctest::Approx(-556).epsilon(0.001));

    CHECK(MetersBetween(kFrom, {.latitude = 60.01f, .longitude = 18.02f}) ==
          doctest::Approx(1572).epsilon(0.001));
}

TEST_SUITE_END();
