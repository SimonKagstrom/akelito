#pragma once

#include "gps_data.hh"

#include <cstdint>
#include <etl/vector.h>
#include <optional>

/// The average of the GPS samples in a block
struct AveragedPosition
{
    GpsPosition position;
    /// Of the samples where it's known
    std::optional<float> altitude {};
    /// As the altitude
    std::optional<float> hdop {};
    /// The middle of the samples, in seconds since the epoch
    uint32_t utc;

    bool operator==(const AveragedPosition& other) const = default;
};

/**
 * @brief Averages the GPS positions over blocks of kBlockSeconds, which removes most of their
 * jitter
 *
 * The jitter otherwise adds several percent to the distance between the positions, and the speed of
 * the GPS can be off by as much. The blocks are aligned to the UTC, so that all users of the same
 * samples get the same averages. A block is done with a sample of its last second, or of a later
 * block (when that one is missed).
 *
 * Blocks where the average speed is below kMinimumSpeed are standing still, and are dropped, since
 * the position drifts then.
 */
class PositionAverager
{
public:
    static constexpr uint32_t kBlockSeconds = 5;
    /// In m/s. Slower is standing still, since the GPS speed is seldom exactly zero
    static constexpr float kMinimumSpeed = 0.5f;

    /// The averages of the blocks done by a sample. Two after a missed last second
    using Averages = etl::vector<AveragedPosition, 2>;

    /**
     * @brief Add a sample, normally one a second
     *
     * @param utc the time of the sample, in seconds since the epoch. Increasing
     * @param data the GPS data at that time
     *
     * @return the averages of the blocks which are done, in order
     */
    Averages Add(uint32_t utc, const GpsData& data);

    /**
     * @brief End the current block, e.g., at a pause
     *
     * @return the average of its samples, if there are any and they are moving
     */
    std::optional<AveragedPosition> Flush();

private:
    // Sums relative to the first sample, so that they keep the precision of a float
    struct Block
    {
        GpsPosition first_position;
        float latitude_sum;
        float longitude_sum;
        // In m/s
        float speed_sum;
        float altitude_sum;
        float hdop_sum;
        uint32_t first_utc;
        uint32_t utc_sum;
        // The utc divided by kBlockSeconds
        uint32_t index;
        uint16_t count;
        uint16_t altitude_count;
        uint16_t hdop_count;
    };

    std::optional<Block> m_block;
};
