#pragma once

#include "hal/i_input.hh"
#include "i_display_properties.hh"
#include "touch_tracker.hh"

#include <cstdint>
#include <optional>

/**
 * Turns touches into the offset of a screen which is dragged down by its top, see SlidingDisplay.
 *
 * Only follows the finger. The owner moves the screen, also to where it should go on release.
 */
class ScreenDragger
{
public:
    enum class State : uint8_t
    {
        kDragging,
        // Released above kSwitchOffset, or at or below it
        kReleasedToTop,
        kReleasedToBottom,
    };

    struct Drag
    {
        // 0 to the display height
        uint16_t offset;
        State state;
    };

    /// The screen can be grabbed by this many rows at the top
    static constexpr auto kGrabHeight = 20;

    /// Released at or below this offset (the bottom third), the revealed screen takes over
    static constexpr uint16_t kSwitchOffset = hal::GetDisplayExtents().height * 2 / 3;

    /**
     * @brief Feed an input event. Only call it while dragging is allowed
     *
     * @return the drag, or nullopt if the event isn't part of one, i.e., if it's for the screens
     */
    std::optional<Drag> OnInput(const hal::IInput::Event& event);

    /** Stop dragging, and ignore the rest of the touch */
    void Cancel();

    bool IsDragging() const
    {
        return m_dragging;
    }

private:
    Drag Release();

    TouchTracker m_tracker;
    uint16_t m_offset {0};
    bool m_dragging {false};
};
