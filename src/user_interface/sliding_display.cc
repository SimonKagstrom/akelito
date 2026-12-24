#include "sliding_display.hh"

#include "debug_assert.hh"
#include "i_display_properties.hh"

#include <algorithm>

namespace
{

constexpr auto kDisplay = hal::GetDisplayExtents();
constexpr auto kEdgeRows = 2;
constexpr auto kRowBytes = kDisplay.width * 3 / 8;

// A white line above a cyan, in packed 3-bit color
constexpr auto kEdge = []() {
    constexpr auto kCyan = std::array<uint8_t, 3> {0b01101101, 0b10110110, 0b11011011};
    std::array<uint8_t, kRowBytes * kEdgeRows> out;

    out.fill(0xff);
    for (auto i = 0; i < kRowBytes; ++i)
    {
        out[kRowBytes + i] = kCyan[i % kCyan.size()];
    }

    return out;
}();

} // namespace

SlidingDisplay::Layer::Layer(hal::IRowDisplay& display)
    : m_display(display)
{
}

void
SlidingDisplay::Layer::SetVisible(uint16_t offset, uint16_t height)
{
    m_offset = offset;
    m_visible_height = height;
}

void
SlidingDisplay::Layer::WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565)
{
    if (auto visible = ClipHeight(y, height))
    {
        m_display.WriteRgb565Rows(m_offset + y, visible, rgb565);
    }
}

void
SlidingDisplay::Layer::WriteRgb111Rows(uint16_t y, uint16_t height, const uint8_t* rgb111)
{
    if (auto visible = ClipHeight(y, height))
    {
        m_display.WriteRgb111Rows(m_offset + y, visible, rgb111);
    }
}

void
SlidingDisplay::Layer::ShiftRows(uint16_t y, uint16_t height, int16_t distance)
{
    // Not used by the SlidingDisplay, so only within the visible part
    debug_assert(y + height <= m_visible_height);
    debug_assert(y + distance >= 0 && y + distance + height <= m_visible_height);

    m_display.ShiftRows(m_offset + y, height, distance);
}

uint16_t
SlidingDisplay::Layer::ClipHeight(uint16_t y, uint16_t height) const
{
    // Only the end can be hidden, so the data always starts at the first row
    return std::clamp<int>(m_visible_height - y, 0, height);
}

void
SlidingDisplay::Layer::Flip()
{
    // See SlidingDisplay::Flip()
}

void
SlidingDisplay::Layer::SetActive(bool)
{
    // The owner of the real display handles this
}


void
SlidingDisplay::BufferedLayer::WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565)
{
    m_frame.WriteRgb565Rows(y, height, rgb565);
    Show(y, height);
}

void
SlidingDisplay::BufferedLayer::WriteRgb111Rows(uint16_t y, uint16_t height, const uint8_t* rgb111)
{
    m_frame.WriteRgb111Rows(y, height, rgb111);
    Show(y, height);
}

void
SlidingDisplay::BufferedLayer::ShiftRows(uint16_t y, uint16_t height, int16_t distance)
{
    m_frame.ShiftRows(y, height, distance);
    Show(y + distance, height);
}

void
SlidingDisplay::BufferedLayer::Show(uint16_t y, uint16_t height)
{
    const auto visible = ClipHeight(y, height);

    // One at a time, since the rows of the frame are in any order
    for (auto row = y; row < y + visible; ++row)
    {
        m_display.WriteRgb111Rows(m_offset + row, 1, m_frame.GetRowPixels(row).data());
    }
}


SlidingDisplay::SlidingDisplay(hal::IRowDisplay& display)
    : m_display(display)
    , m_front(display)
    , m_back(display)
{
    UpdateLayers();
}

hal::IRowDisplay&
SlidingDisplay::GetFront()
{
    return m_front;
}

hal::IRowDisplay&
SlidingDisplay::GetBack()
{
    return m_back;
}

SlidingDisplay::Rows
SlidingDisplay::SetOffset(uint16_t offset)
{
    debug_assert(offset <= kDisplay.height);

    if (offset == m_offset)
    {
        return {};
    }

    const auto old_offset = m_offset;
    const auto old_back_height = m_back.GetVisibleHeight();

    m_offset = offset;
    UpdateLayers();

    const auto back_height = m_back.GetVisibleHeight();

    // The front rows which are visible both before and after are moved, not redrawn
    const auto kept_front_height = kDisplay.height - std::max(offset, old_offset);
    if (kept_front_height > 0)
    {
        m_display.ShiftRows(old_offset, kept_front_height, offset - old_offset);
    }

    if (back_height > old_back_height)
    {
        m_back.Show(old_back_height, back_height - old_back_height);
    }

    // The edge is between the back and the front
    if (offset > back_height)
    {
        m_display.WriteRgb111Rows(back_height, offset - back_height, kEdge.data());
    }

    // Only the newly revealed rows of the front are needed, from its bottom
    if (offset < old_offset)
    {
        return {.y = static_cast<uint16_t>(kDisplay.height - old_offset),
                .height = static_cast<uint16_t>(old_offset - offset)};
    }

    return {};
}

void
SlidingDisplay::Flip()
{
    m_display.Flip();
}

void
SlidingDisplay::UpdateLayers()
{
    // No edge when the back is fully revealed
    const auto edge = m_offset == kDisplay.height ? 0 : std::min<int>(m_offset, kEdgeRows);

    m_front.SetVisible(m_offset, kDisplay.height - m_offset);
    m_back.SetVisible(0, m_offset - edge);
}
