#include "position_offset.hh"

#include <cmath>
#include <numbers>

PositionOffset
OffsetBetween(const GpsPosition& from, const GpsPosition& to)
{
    constexpr auto kMetersPerDegree = 111195.0f;
    constexpr auto kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

    const auto middle = from.latitude + (to.latitude - from.latitude) / 2;

    return {
        .east = (to.longitude - from.longitude) * kMetersPerDegree *
                std::cos(middle * kRadiansPerDegree),
        .north = (to.latitude - from.latitude) * kMetersPerDegree,
    };
}

float
MetersBetween(const GpsPosition& from, const GpsPosition& to)
{
    const auto offset = OffsetBetween(from, to);

    return std::hypot(offset.east, offset.north);
}
