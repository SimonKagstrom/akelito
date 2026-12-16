#pragma once

#include "hal/i_input.hh"

#include <cstdint>
#include <optional>

/** Follows a touch from down to up */
class TouchTracker
{
public:
    enum class Phase : uint8_t
    {
        kDown,
        kMove,
        kUp,
    };

    struct Touch
    {
        int start_x;
        int start_y;
        // From the start
        int dx;
        int dy;
        Phase phase;
    };

    /**
     * @brief Feed an input event. A touch down always starts a new touch
     *
     * @return the touch, or nullopt if the event isn't part of one, e.g., if the touch down was
     * never seen
     */
    std::optional<Touch> OnInput(const hal::IInput::Event& event)
    {
        using EventType = hal::IInput::EventType;

        if (event.type == EventType::kTouchDown)
        {
            m_start_x = event.x;
            m_start_y = event.y;
            m_touching = true;

            return MakeTouch(event, Phase::kDown);
        }
        if (!m_touching)
        {
            return std::nullopt;
        }
        if (event.type == EventType::kTouchMove)
        {
            return MakeTouch(event, Phase::kMove);
        }
        if (event.type == EventType::kTouchUp)
        {
            m_touching = false;

            return MakeTouch(event, Phase::kUp);
        }

        return std::nullopt;
    }

    /** Ignore the rest of the current touch, if any */
    void Cancel()
    {
        m_touching = false;
    }

private:
    Touch MakeTouch(const hal::IInput::Event& event, Phase phase) const
    {
        return {.start_x = m_start_x,
                .start_y = m_start_y,
                .dx = event.x - m_start_x,
                .dy = event.y - m_start_y,
                .phase = phase};
    }

    int m_start_x {0};
    int m_start_y {0};
    bool m_touching {false};
};
