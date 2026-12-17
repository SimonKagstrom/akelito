#pragma once

#include "hal/i_row_display.hh"

#include <array>
#include <cstdint>

/**
 * Two full-size displays which share a real one, like the draggable screens on the Amiga.
 *
 * The front can be slid down, which reveals the top of the back behind it. What's drawn outside
 * of the visible part of either is dropped, so it must be redrawn when it becomes visible. The
 * visible part of the front is moved with IRowDisplay::ShiftRows(), so only newly revealed rows
 * are redrawn.
 *
 * While both are visible, the last rows of the back are covered by lines, to show the edge.
 *
 * Doesn't know about LVGL. Use from a single thread.
 */
class SlidingDisplay
{
public:
    /// Rows in the coordinates of the front or back. Empty if the height is 0
    struct Rows
    {
        uint16_t y;
        uint16_t height;
    };

    struct RowsToRedraw
    {
        Rows front;
        Rows back;
    };

    /** @brief Starts with the front covering the back */
    explicit SlidingDisplay(hal::IRowDisplay& display);

    SlidingDisplay(const SlidingDisplay&) = delete;
    SlidingDisplay& operator=(const SlidingDisplay&) = delete;

    /**
     * @brief The displays to draw on. SwapFrontAndBack() changes which is which.
     *
     * Flip(), Enable() and Disable() do nothing on these, since the real display is shared
     */
    hal::IRowDisplay& GetFront();
    hal::IRowDisplay& GetBack();

    /**
     * @brief Slide the front, and draw the edge lines above it
     *
     * Call between redraws, since the visible rows are moved.
     *
     * @param offset the first row of the front on the real display, 0 (covers the back) to
     * kDisplayHeight (fully reveals it)
     *
     * @return the newly revealed rows, to redraw before the next Flip()
     */
    [[nodiscard]] RowsToRedraw SetOffset(uint16_t offset);

    uint16_t GetOffset() const
    {
        return m_offset;
    }

    /**
     * @brief Make the fully revealed back the new front, at offset 0.
     *
     * Only valid at offset kDisplayHeight. Nothing needs to be redrawn
     */
    void SwapFrontAndBack();

    /** @brief Flip the real display. Call when both the front and back have been drawn */
    void Flip();

private:
    // The first rows are visible, starting at an offset on the real display
    class Layer final : public hal::IRowDisplay
    {
    public:
        explicit Layer(hal::IRowDisplay& display);

        void SetVisible(uint16_t offset, uint16_t height);

        uint16_t GetVisibleHeight() const
        {
            return m_visible_height;
        }

        void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) final;
        void WriteRgb111Rows(uint16_t y, uint16_t height, const uint8_t* rgb111) final;
        // Only within the visible part
        void ShiftRows(uint16_t y, uint16_t height, int16_t distance) final;
        void Flip() final;

    private:
        void SetActive(bool active) final;

        // The number of visible rows, 0 if all are hidden
        uint16_t ClipHeight(uint16_t y, uint16_t height) const;

        hal::IRowDisplay& m_display;
        uint16_t m_offset {0};
        uint16_t m_visible_height {0};
    };

    void UpdateLayers();

    hal::IRowDisplay& m_display;
    std::array<Layer, 2> m_layers;
    Layer* m_front;
    Layer* m_back;
    uint16_t m_offset {0};
};
