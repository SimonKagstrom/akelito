#pragma once

#include "hal/i_input.hh"
#include "touch_tracker.hh"

#include <cstdint>
#include <cstdlib>
#include <optional>

// Detects swipes from touch down to touch up
class SwipeDetector
{
public:
    enum class Direction : uint8_t
    {
        kLeft,
        kRight,
        kUp,
        kDown,
    };

    // Shorter movements are taps
    static constexpr auto kMinDistance = 40;

    /** Feed an input event. @return the direction when a swipe is completed */
    std::optional<Direction> OnInput(const hal::IInput::Event& event)
    {
        const auto touch = m_tracker.OnInput(event);

        if (!touch || touch->phase != TouchTracker::Phase::kUp)
        {
            return std::nullopt;
        }

        const auto dx = touch->dx;
        const auto dy = touch->dy;

        if (std::abs(dx) >= std::abs(dy))
        {
            if (std::abs(dx) < kMinDistance)
            {
                return std::nullopt;
            }
            return dx < 0 ? Direction::kLeft : Direction::kRight;
        }
        if (std::abs(dy) < kMinDistance)
        {
            return std::nullopt;
        }

        return dy < 0 ? Direction::kUp : Direction::kDown;
    }

private:
    TouchTracker m_tracker;
};
