#pragma once

#include "hal/i_input.hh"
#include "touch_tracker.hh"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <optional>

/**
 * Turns vertical touch drags into a scroll position, which follows the finger: dragging up
 * scrolls forward. A drag which starts horizontally is ignored, e.g., for swipes left/right.
 */
class DragScroller
{
public:
    /// The touch must move this far before it's a drag, to tell it from taps and swipes
    static constexpr auto kStartDistance = 8;

    /**
     * @brief Feed an input event
     *
     * @param scroll the current scroll position, kept on touch down
     * @param max_scroll the furthest scroll position, i.e., 0 if the content fits
     *
     * @return the new scroll position while dragging, or nullopt if the event isn't part of a
     * vertical drag
     */
    std::optional<int> OnInput(const hal::IInput::Event& event, int scroll, int max_scroll)
    {
        const auto touch = m_tracker.OnInput(event);

        if (!touch)
        {
            return std::nullopt;
        }
        if (touch->phase == TouchTracker::Phase::kDown)
        {
            m_start_scroll = scroll;
            m_state = State::kUndecided;

            return std::nullopt;
        }

        if (m_state == State::kUndecided)
        {
            if (std::max(std::abs(touch->dx), std::abs(touch->dy)) < kStartDistance)
            {
                return std::nullopt;
            }
            m_state =
                std::abs(touch->dy) > std::abs(touch->dx) ? State::kScrolling : State::kIgnored;
        }
        if (m_state != State::kScrolling)
        {
            return std::nullopt;
        }

        return std::clamp(m_start_scroll - touch->dy, 0, std::max(max_scroll, 0));
    }

    /** Ignore the rest of the current touch, e.g., when the content is replaced */
    void Cancel()
    {
        m_tracker.Cancel();
    }

private:
    enum class State : uint8_t
    {
        kUndecided,
        kScrolling,
        kIgnored,
    };

    TouchTracker m_tracker;
    int m_start_scroll {0};
    State m_state {State::kUndecided};
};
