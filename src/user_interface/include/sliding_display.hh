#pragma once

#include "hal/i_row_display.hh"
#include "i_display_properties.hh"
#include "rgb111_frame.hh"

#include <cstdint>

/**
 * Two full-size displays which share a real one, like the draggable screens on the Amiga.
 *
 * The front can be slid down, which reveals the top of the back behind it. What's drawn outside
 * of the visible part of the front is dropped, so it must be redrawn when it becomes visible. The
 * visible part of the front is moved with IRowDisplay::ShiftRows(), so only newly revealed rows
 * are redrawn.
 *
 * The back keeps all its rows (~12 KB), so revealing it only copies them, and it can be drawn
 * while it's hidden.
 *
 * While both are visible, the last rows of the back are covered by lines, to show the edge.
 *
 * Doesn't know about LVGL. Use from a single thread.
 */
class SlidingDisplay
{
public:
    /// Rows in the coordinates of the front. Empty if the height is 0
    struct Rows
    {
        uint16_t y;
        uint16_t height;
    };

    /** @brief Starts with the front covering the back */
    explicit SlidingDisplay(hal::IRowDisplay& display);

    SlidingDisplay(const SlidingDisplay&) = delete;
    SlidingDisplay& operator=(const SlidingDisplay&) = delete;

    /**
     * @brief The displays to draw on.
     *
     * Flip(), Enable() and Disable() do nothing on these, since the real display is shared
     */
    hal::IRowDisplay& GetFront();
    hal::IRowDisplay& GetBack();

    /**
     * @brief Slide the front, show the revealed rows of the back, and draw the edge lines above
     * the front
     *
     * Call between redraws, since the visible rows are moved.
     *
     * @param offset the first row of the front on the real display, 0 (covers the back) to
     * the display height (fully reveals it)
     *
     * @return the newly revealed rows of the front, to redraw before the next Flip()
     */
    [[nodiscard]] Rows SetOffset(uint16_t offset);

    uint16_t GetOffset() const
    {
        return m_offset;
    }

    /** @brief Flip the real display. Call when both the front and back have been drawn */
    void Flip();

private:
    // The first rows are visible, starting at an offset on the real display
    class Layer : public hal::IRowDisplay
    {
    public:
        explicit Layer(hal::IRowDisplay& display);

        void SetVisible(uint16_t offset, uint16_t height);

        uint16_t GetVisibleHeight() const
        {
            return m_visible_height;
        }

        void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) override;
        void WriteRgb111Rows(uint16_t y, uint16_t height, const uint8_t* rgb111) override;
        // Only within the visible part
        void ShiftRows(uint16_t y, uint16_t height, int16_t distance) override;
        void Flip() final;

    protected:
        // The number of visible rows, 0 if all are hidden
        uint16_t ClipHeight(uint16_t y, uint16_t height) const;

        hal::IRowDisplay& m_display;
        uint16_t m_offset {0};
        uint16_t m_visible_height {0};

    private:
        void SetActive(bool active) final;
    };

    // Keeps all rows, and passes on the visible ones
    class BufferedLayer final : public Layer
    {
    public:
        using Layer::Layer;

        void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) final;
        void WriteRgb111Rows(uint16_t y, uint16_t height, const uint8_t* rgb111) final;
        // Anywhere. The rows left behind must be redrawn, as usual
        void ShiftRows(uint16_t y, uint16_t height, int16_t distance) final;

        // Copy the visible part of the rows to the real display
        void Show(uint16_t y, uint16_t height);

    private:
        Rgb111Frame<hal::GetDisplayExtents().width, hal::GetDisplayExtents().height> m_frame;
    };

    void UpdateLayers();

    hal::IRowDisplay& m_display;
    Layer m_front;
    BufferedLayer m_back;
    uint16_t m_offset {0};
};
