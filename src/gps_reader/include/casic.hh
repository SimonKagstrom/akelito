#pragma once

#include "hal/i_gps.hh"

#include <array>
#include <cstdint>
#include <optional>

/// Binary messages of the CASIC protocol, used by the AT6558 GPS
namespace casic
{

/// A message with the header, length, class, ID and checksum around the payload
template <size_t PayloadSize>
using Message = std::array<uint8_t, PayloadSize + 10>;

/**
 * @brief An AID-INI message, with an approximate position and time for a faster fix
 *
 * @param position the position, without a height
 * @param position_accuracy the estimated accuracy of the position, in meters
 * @param utc the time, in seconds since the epoch. Sent as GPS time
 * @param time_accuracy the estimated accuracy of the time, in seconds
 */
Message<56> AidIni(std::optional<GpsPosition> position,
                   float position_accuracy,
                   std::optional<uint32_t> utc,
                   float time_accuracy);

} // namespace casic
