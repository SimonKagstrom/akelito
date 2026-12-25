#pragma once

#include <cstdint>

enum class WorkoutControl : uint8_t
{
    kOff,
    kRunning,
    kPaused,

    kValueCount,
};
