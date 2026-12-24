#include "casic.hh"

#include <algorithm>
#include <bit>
#include <cstring>
#include <span>

namespace
{

// The fields are little endian, as the target
static_assert(std::endian::native == std::endian::little);

constexpr uint8_t kClassAid = 0x0b;
constexpr uint8_t kIdAidIni = 0x01;

// 1980-01-06 00:00:00 UTC, in seconds since the epoch
constexpr uint32_t kGpsEpoch = 315964800;
// GPS time is ahead of UTC since 2017, and no more are planned
constexpr uint32_t kLeapSeconds = 18;
constexpr uint32_t kSecondsPerWeek = 7 * 24 * 60 * 60;

// AID-INI flags
constexpr uint8_t kPositionValid = 1 << 0;
constexpr uint8_t kTimeValid = 1 << 1;
constexpr uint8_t kLatitudeLongitude = 1 << 5;
constexpr uint8_t kHeightInvalid = 1 << 6;

template <typename T>
void
Put(std::span<uint8_t> payload, size_t offset, T value)
{
    std::memcpy(payload.data() + offset, &value, sizeof(value));
}

/// Fill in the header, length, class, ID and checksum around the payload
template <size_t PayloadSize>
casic::Message<PayloadSize>
Frame(uint8_t message_class, uint8_t id, std::span<const uint8_t, PayloadSize> payload)
{
    static_assert(PayloadSize % 4 == 0);

    casic::Message<PayloadSize> out {0xba, 0xce};
    Put<uint16_t>(out, 2, PayloadSize);
    out[4] = message_class;
    out[5] = id;
    std::ranges::copy(payload, out.begin() + 6);

    // The sum of the 32-bit words from the length to the end of the payload
    uint32_t checksum = 0;
    for (auto i = 2u; i < PayloadSize + 6; i += 4)
    {
        uint32_t word;
        std::memcpy(&word, out.data() + i, sizeof(word));
        checksum += word;
    }
    Put(out, PayloadSize + 6, checksum);

    return out;
}

} // namespace

casic::Message<56>
casic::AidIni(std::optional<GpsPosition> position,
              float position_accuracy,
              std::optional<uint32_t> utc,
              float time_accuracy)
{
    std::array<uint8_t, 56> payload {};
    uint8_t flags = kLatitudeLongitude | kHeightInvalid;

    if (position)
    {
        Put<double>(payload, 0, position->latitude);
        Put<double>(payload, 8, position->longitude);
        Put(payload, 36, position_accuracy);
        flags |= kPositionValid;
    }

    if (utc)
    {
        const auto gps_time = *utc - kGpsEpoch + kLeapSeconds;

        Put<double>(payload, 24, gps_time % kSecondsPerWeek);
        Put(payload, 40, time_accuracy);
        Put<uint16_t>(payload, 52, gps_time / kSecondsPerWeek);
        flags |= kTimeValid;
    }
    payload[55] = flags;

    return Frame(kClassAid, kIdAidIni, std::span<const uint8_t, 56>(payload));
}
