#pragma once

#include "hal/i_input.hh"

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
        using EventType = hal::IInput::EventType;

        if (event.type == EventType::kTouchDown)
        {
            m_start_x = event.x;
            m_start_y = event.y;
            m_touching = true;
            return std::nullopt;
        }
        if (event.type != EventType::kTouchUp || !m_touching)
        {
            return std::nullopt;
        }
        m_touching = false;

        const auto dx = event.x - m_start_x;
        const auto dy = event.y - m_start_y;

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
    int m_start_x {0};
    int m_start_y {0};
    bool m_touching {false};
};
