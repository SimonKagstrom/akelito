#include "screen_slide.hh"

#include "debug_assert.hh"
#include "i_display_properties.hh"

#include <algorithm>
#include <cmath>

namespace
{

constexpr int32_t kHeight = hal::GetDisplayExtents().height;

// From standstill
int32_t
DistanceAfter(int32_t time_ms)
{
    constexpr auto kFull = ScreenSlide::kFullDurationMs;

    return kHeight * time_ms * time_ms / (kFull * kFull);
}

// The inverse, rounded up to always cover the distance
uint32_t
DurationOf(int32_t distance)
{
    return std::ceil(ScreenSlide::kFullDurationMs *
                     std::sqrt(static_cast<float>(distance) / kHeight));
}

} // namespace

ScreenSlide::ScreenSlide(Direction direction, uint16_t offset, uint32_t start_time_ms)
    : m_start_time_ms(start_time_ms)
    , m_duration_ms(DurationOf(direction == Direction::kDown ? kHeight - offset : offset))
    , m_start_offset(offset)
    , m_direction(direction)
{
    debug_assert(offset <= kHeight);
}

uint16_t
ScreenSlide::GetOffset(uint32_t now_ms) const
{
    const auto elapsed = std::min(now_ms - m_start_time_ms, m_duration_ms);

    if (m_direction == Direction::kDown)
    {
        return std::min(m_start_offset + DistanceAfter(elapsed), kHeight);
    }

    // Up is down, but backwards in time
    return std::min<int32_t>(DistanceAfter(m_duration_ms - elapsed), m_start_offset);
}

bool
ScreenSlide::IsDone(uint32_t now_ms) const
{
    return now_ms - m_start_time_ms >= m_duration_ms;
}
