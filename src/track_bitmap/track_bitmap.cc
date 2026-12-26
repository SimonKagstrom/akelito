#include "track_bitmap.hh"

#include <algorithm>
#include <cmath>
#include <cstdlib>

uint32_t
TrackBitmap::Clear()
{
    m_pixels.reset();
    m_bounds = std::nullopt;
    m_current = std::nullopt;
    m_view = {};

    return ++m_generation;
}

uint32_t
TrackBitmap::MoveTo(const PositionOffset& position)
{
    const auto pixel = Include(position);

    if (pixel != m_current)
    {
        Set(pixel);
        m_current = pixel;
        m_generation++;
    }

    return m_generation;
}

uint32_t
TrackBitmap::LineTo(const PositionOffset& position)
{
    const auto to = Include(position);

    // After Include(), which can move it
    auto pixel = m_current.value_or(to);
    if (pixel == m_current && pixel == to)
    {
        return m_generation;
    }

    // Bresenham's algorithm
    const auto dx = std::abs(to.x - pixel.x);
    const auto dy = -std::abs(to.y - pixel.y);
    const auto step_x = pixel.x < to.x ? 1 : -1;
    const auto step_y = pixel.y < to.y ? 1 : -1;
    auto error = dx + dy;

    Set(pixel);
    while (pixel != to)
    {
        const auto twice = 2 * error;

        if (twice >= dy)
        {
            error += dy;
            pixel.x += step_x;
        }
        if (twice <= dx)
        {
            error += dx;
            pixel.y += step_y;
        }
        Set(pixel);
    }

    m_current = to;

    return ++m_generation;
}

TrackBitmap::Pixel
TrackBitmap::ToPixel(const PositionOffset& position) const
{
    // Rounded down also when negative, as in ZoomOut()
    return {
        .x = static_cast<int>(
            std::floor((position.east - m_view.top_left.east) / m_view.meters_per_pixel)),
        .y = static_cast<int>(
            std::floor((m_view.top_left.north - position.north) / m_view.meters_per_pixel)),
    };
}

TrackBitmap::Pixel
TrackBitmap::Include(const PositionOffset& position)
{
    auto pixel = ToPixel(position);

    if (pixel.x >= 0 && pixel.x < kWidth && pixel.y >= 0 && pixel.y < kHeight)
    {
        return pixel;
    }

    auto bounds = BoundsWith(pixel);
    while (bounds.max.x - bounds.min.x >= kWidth || bounds.max.y - bounds.min.y >= kHeight)
    {
        ZoomOut();
        pixel = ToPixel(position);
        bounds = BoundsWith(pixel);
    }

    // To the middle
    const auto right = (kWidth - 1 - bounds.min.x - bounds.max.x) / 2;
    const auto down = (kHeight - 1 - bounds.min.y - bounds.max.y) / 2;
    Move(right, down);

    return {.x = pixel.x + right, .y = pixel.y + down};
}

TrackBitmap::Bounds
TrackBitmap::BoundsWith(Pixel pixel) const
{
    if (!m_bounds)
    {
        return {.min = pixel, .max = pixel};
    }

    return {
        .min = {.x = std::min(m_bounds->min.x, pixel.x), .y = std::min(m_bounds->min.y, pixel.y)},
        .max = {.x = std::max(m_bounds->max.x, pixel.x), .y = std::max(m_bounds->max.y, pixel.y)},
    };
}

void
TrackBitmap::Move(int right, int down)
{
    m_view.top_left.east -= right * m_view.meters_per_pixel;
    m_view.top_left.north += down * m_view.meters_per_pixel;

    if (!m_bounds)
    {
        return;
    }

    // All set pixels stay in the picture, so none of them wraps to another row
    const auto distance = down * kWidth + right;
    if (distance > 0)
    {
        m_pixels <<= distance;
    }
    else
    {
        m_pixels >>= -distance;
    }

    for (auto pixel : {&m_bounds->min, &m_bounds->max, &*m_current})
    {
        pixel->x += right;
        pixel->y += down;
    }
}

void
TrackBitmap::ZoomOut()
{
    // The top left corner stays where it is
    m_view.meters_per_pixel *= 2;

    // In place, since the pixels which are read are always after the written one
    for (auto y = 0; y < kHeight; y++)
    {
        for (auto x = 0; x < kWidth; x++)
        {
            const auto in_picture = x < kWidth / 2 && y < kHeight / 2;

            m_pixels[IndexOf(x, y)] =
                in_picture && (IsSet(2 * x, 2 * y) || IsSet(2 * x + 1, 2 * y) ||
                               IsSet(2 * x, 2 * y + 1) || IsSet(2 * x + 1, 2 * y + 1));
        }
    }

    for (auto pixel : {&m_bounds->min, &m_bounds->max, &*m_current})
    {
        pixel->x /= 2;
        pixel->y /= 2;
    }
}

void
TrackBitmap::Set(Pixel pixel)
{
    m_pixels.set(IndexOf(pixel.x, pixel.y));
    m_bounds = BoundsWith(pixel);
}
