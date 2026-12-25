#pragma once

#include "hal/i_gps.hh"

/// In meters
struct PositionOffset
{
    float east;
    float north;
};

/**
 * @brief The offset between two positions
 *
 * On a flat surface, which is accurate enough for distances up to at least tens of kilometers. Not
 * across the 180th meridian.
 */
PositionOffset OffsetBetween(const GpsPosition& from, const GpsPosition& to);

/// The straight line between two positions, see OffsetBetween()
float MetersBetween(const GpsPosition& from, const GpsPosition& to);
