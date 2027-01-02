#pragma once

#include <cstdint>

/**
 * The offset of a released screen over time, until it's at the top or bottom. See SlidingDisplay.
 *
 * Like gravity: it falls down from standstill, or is thrown up and just reaches the top. The
 * acceleration is constant, so short slides are also faster.
 */
class ScreenSlide
{
public:
    enum class Direction : uint8_t
    {
        kUp,
        kDown,
    };

    /// For the full height of the display
    static constexpr int32_t kFullDurationMs = 250;

    /**
     * @param direction where to slide, i.e., to offset 0 or to the display height
     * @param offset where to slide from, 0 to the display height
     * @param start_time_ms the current time
     */
    ScreenSlide(Direction direction, uint16_t offset, uint32_t start_time_ms);

    Direction GetDirection() const
    {
        return m_direction;
    }

    /** @brief The offset at this time, 0 to the display height */
    uint16_t GetOffset(uint32_t now_ms) const;

    /** @brief If the top or bottom has been reached. Directly, if it started there */
    bool IsDone(uint32_t now_ms) const;

private:
    uint32_t m_start_time_ms;
    uint32_t m_duration_ms;
    uint16_t m_start_offset;
    Direction m_direction;
};
