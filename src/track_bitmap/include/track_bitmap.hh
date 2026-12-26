#pragma once

#include "position_offset.hh"

#include <bitset>
#include <cstdint>
#include <optional>

/**
 * @brief A small 1-bit picture of a track, with north up
 *
 * Follows the track without storing its points: The picture is moved when the track leaves it, and
 * zoomed out when it no longer fits. Zooming out merges 2x2 pixels to one, so it can't zoom in
 * again.
 */
class TrackBitmap
{
public:
    static constexpr int kWidth = 88;
    static constexpr int kHeight = 64;
    /// Before zooming out, which doubles it
    static constexpr float kMetersPerPixel = 2.0f;

    /// From the top left corner
    struct Pixel
    {
        int x;
        int y;

        bool operator==(const Pixel&) const = default;
    };

    void Clear();

    /**
     * @brief Continue the track from a position, without a line to it
     *
     * @param position relative to any point which is the same for all of the track
     */
    void MoveTo(const PositionOffset& position);

    /// Add a line from the last position, if any
    void LineTo(const PositionOffset& position);

    /// If the track passes the pixel, which must be in the picture
    bool IsSet(int x, int y) const
    {
        return m_pixels.test(IndexOf(x, y));
    }

    /// The last position, or nullopt if the track is empty
    std::optional<Pixel> Current() const
    {
        return m_current;
    }

    /// Changes each time the picture (or the last position in it) does
    uint32_t Generation() const
    {
        return m_generation;
    }

private:
    // Inclusive
    struct Bounds
    {
        Pixel min;
        Pixel max;
    };

    // What the picture shows. Initially with the first position in the middle
    struct View
    {
        PositionOffset top_left {.east = -kWidth / 2 * kMetersPerPixel,
                                 .north = kHeight / 2 * kMetersPerPixel};
        float meters_per_pixel {kMetersPerPixel};
    };

    static constexpr unsigned IndexOf(int x, int y)
    {
        return y * kWidth + x;
    }

    // Can be outside of the picture
    Pixel ToPixel(const PositionOffset& position) const;

    // Move and zoom out until the position is in the picture, and return its pixel
    Pixel Include(const PositionOffset& position);
    // With the track
    Bounds BoundsWith(Pixel pixel) const;
    void Move(int right, int down);
    // Not when empty
    void ZoomOut();

    void Set(Pixel pixel);

    std::bitset<kWidth * kHeight> m_pixels;

    // Of the set pixels
    std::optional<Bounds> m_bounds;
    std::optional<Pixel> m_current;

    View m_view;
    uint32_t m_generation {0};
};
