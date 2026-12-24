#pragma once

#include <cstdint>

enum class WorkoutState : uint8_t
{
    kOff,
    kRunning,
    kPaused,

    kValueCount,
};
