#pragma once

#include <cstdint>

/// Selects how the positions are averaged, see PositionAverager
enum class WorkoutMode : uint8_t
{
    kRunning,
    kCycling,
    // All positions as they are, e.g., to evaluate the averaging
    kRaw,

    kValueCount,
};
