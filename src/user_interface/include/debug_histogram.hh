#pragma once

#include "i_hourly_histogram.hh"

#include <string_view>

/// Temporary: an hourly histogram shown as a QR code, to debug e.g., the power use
struct DebugHistogram
{
    /// Short, since it's shown on the same line as the BLE status
    std::string_view name;
    IHourlyHistogram& histogram;
};
