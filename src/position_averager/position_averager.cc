#include "position_averager.hh"

#include <utility>

namespace
{

constexpr auto kMetersPerSecondPerKnot = 0.514444f;

std::optional<float>
Average(float sum, uint16_t count)
{
    if (count == 0)
    {
        return std::nullopt;
    }

    return sum / count;
}

} // namespace

PositionAverager::PositionAverager(WorkoutMode mode)
    : m_block_seconds(BlockSeconds(mode))
    , m_minimum_speed(mode == WorkoutMode::kRaw ? 0 : kMinimumSpeed)
{
}

PositionAverager::Averages
PositionAverager::Add(uint32_t utc, const GpsData& data)
{
    const auto index = utc / m_block_seconds;

    Averages out;
    const auto add_flushed = [this, &out]() {
        if (const auto average = Flush())
        {
            out.push_back(*average);
        }
    };

    if (m_block && m_block->index != index)
    {
        add_flushed();
    }

    if (!m_block)
    {
        m_block = Block {.first_position = data.position,
                         .latitude_sum = 0,
                         .longitude_sum = 0,
                         .speed_sum = 0,
                         .altitude_sum = 0,
                         .hdop_sum = 0,
                         .first_utc = utc,
                         .utc_sum = 0,
                         .index = index,
                         .count = 0,
                         .altitude_count = 0,
                         .hdop_count = 0};
    }

    auto& block = *m_block;
    block.latitude_sum += data.position.latitude - block.first_position.latitude;
    block.longitude_sum += data.position.longitude - block.first_position.longitude;
    block.speed_sum += data.speed * kMetersPerSecondPerKnot;
    block.utc_sum += utc - block.first_utc;
    block.count++;
    if (data.altitude)
    {
        block.altitude_sum += *data.altitude;
        block.altitude_count++;
    }
    if (data.hdop)
    {
        block.hdop_sum += *data.hdop;
        block.hdop_count++;
    }

    if (utc % m_block_seconds == m_block_seconds - 1)
    {
        add_flushed();
    }

    return out;
}

std::optional<AveragedPosition>
PositionAverager::Flush()
{
    const auto block = std::exchange(m_block, std::nullopt);
    if (!block || block->speed_sum < m_minimum_speed * block->count)
    {
        return std::nullopt;
    }

    const auto count = static_cast<float>(block->count);

    return AveragedPosition {
        .position = {.latitude = block->first_position.latitude + block->latitude_sum / count,
                     .longitude = block->first_position.longitude + block->longitude_sum / count},
        .altitude = Average(block->altitude_sum, block->altitude_count),
        .hdop = Average(block->hdop_sum, block->hdop_count),
        .utc = block->first_utc + block->utc_sum / block->count,
    };
}
