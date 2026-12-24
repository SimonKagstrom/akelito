#pragma once

#include "hal/i_input.hh"
#include "i_display_properties.hh"
#include "touch_tracker.hh"

#include <cstdint>
#include <optional>

/**
 * Turns touches into the offset of a header which is dragged out to the left.
 *
 * Only follows the finger. The owner moves the header, also to where it should go on release.
 */
class HeaderDragger
{
public:
    enum class State : uint8_t
    {
        kDragging,
        // Released before kDismissOffset, or at or after it
        kReleasedBack,
        kReleasedOut,
    };

    struct Drag
    {
        // Distance to the left, 0 to the display width
        uint16_t offset;
        State state;
    };

    /// Released at or after this offset (half the width), the header goes out
    static constexpr uint16_t kDismissOffset = hal::GetDisplayExtents().width / 2;

    /**
     * @brief Feed an input event
     *
     * @param event the event
     * @param header_height the header can be grabbed by this many rows at the top
     *
     * @return the drag, or nullopt if the event isn't part of one, i.e., if it's for the rest of
     * the screen
     */
    std::optional<Drag> OnInput(const hal::IInput::Event& event, int header_height);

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
