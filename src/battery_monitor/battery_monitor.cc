#include "battery_monitor.hh"

#include <algorithm>
#include <array>

namespace
{

struct SocPoint
{
    uint16_t millivolts;
    uint8_t soc;
};

// A generic single-cell LiPo discharge curve at rest, in descending voltage. Not measured on the
// Bangle.js 2 cell. The voltage is raised while charging, so the SoC reads high then
constexpr auto kSocTable = std::to_array<SocPoint>({
    {4200, 100},
    {4150, 95},
    {4110, 90},
    {4080, 85},
    {4020, 80},
    {3980, 75},
    {3950, 70},
    {3910, 65},
    {3870, 60},
    {3850, 55},
    {3840, 50},
    {3820, 45},
    {3800, 40},
    {3790, 35},
    {3770, 30},
    {3750, 25},
    {3730, 20},
    {3710, 15},
    {3690, 10},
    {3610, 5},
    {3270, 0},
});

static_assert(std::ranges::is_sorted(kSocTable, std::ranges::greater {}, &SocPoint::millivolts));

} // namespace

BatteryMonitor::BatteryMonitor(hal::IVoltmeter& battery_voltage,
                               uint32_t divider_ratio,
                               hal::IGpio& charging_on,
                               hal::IGpio& charging_done,
                               ApplicationState& state)
    : m_battery_voltage(battery_voltage)
    , m_charging_on(charging_on)
    , m_charging_done(charging_done)
    , m_state(state)
    , m_state_cache(m_state)
    , m_charging_listener(m_charging_on.AttachIrqListener([this](auto) { AwakeFromIsr(); }))
    , m_charging_done_listener(m_charging_done.AttachIrqListener([this](auto) { AwakeFromIsr(); }))
    , m_clock_listener(m_state.AttachListener<AS::clock>(*this))
    , m_standby_mode_listener(m_state.AttachListener<AS::standby_mode>(*this))
    , m_divider_ratio(divider_ratio)
{
}

uint8_t
BatteryMonitor::MillivoltsToSoc(uint32_t millivolts)
{
    if (millivolts >= kSocTable.front().millivolts)
    {
        return kSocTable.front().soc;
    }

    // The first point at or below the voltage. Not the first, since that's handled above
    auto it = std::ranges::find_if(
        kSocTable, [millivolts](const auto& point) { return point.millivolts <= millivolts; });
    if (it == kSocTable.end())
    {
        return kSocTable.back().soc;
    }

    const auto& lo = *it;
    const auto& hi = *(it - 1);
    const auto span_mv = static_cast<uint32_t>(hi.millivolts - lo.millivolts);
    const auto span_soc = static_cast<uint32_t>(hi.soc - lo.soc);

    // Linear interpolation, rounded
    return static_cast<uint8_t>(lo.soc +
                                ((millivolts - lo.millivolts) * span_soc + span_mv / 2) / span_mv);
}

std::optional<uint32_t>
BatteryMonitor::AddSample(uint32_t millivolts)
{
    m_samples[m_next_sample] = static_cast<uint16_t>(std::min(millivolts, 0xffffu));
    m_next_sample = (m_next_sample + 1) % kAverageSamples;
    m_sample_count = std::min<uint8_t>(m_sample_count + 1, kAverageSamples);

    if (m_sample_count < kAverageSamples)
    {
        return std::nullopt;
    }

    uint32_t sum = 0;
    for (auto sample : m_samples)
    {
        sum += sample;
    }

    // Rounded
    return (sum + kAverageSamples / 2) / kAverageSamples;
}

void
BatteryMonitor::ResetAverage()
{
    m_sample_count = 0;
    m_next_sample = 0;
}

std::optional<milliseconds>
BatteryMonitor::OnActivation()
{
    // The done pin is undefined without the charger, since it then floats on the pull-up
    const auto charging = m_charging_on.GetState() && !m_charging_done.GetState();

    auto& cache = m_state_cache.Pull();

    // Measurements from before the standby are stale
    cache.OnChanged<AS::standby_mode>([this]() { ResetAverage(); });

    // The voltage steps when the charger is (dis)connected
    if (charging != m_charging)
    {
        m_charging = charging;
        ResetAverage();
    }

    auto mv = m_battery_voltage.ReadMillivolts();

    if (mv.has_value())
    {
        const auto raw_mv = *mv * m_divider_ratio;
        auto battery_mv = AddSample(raw_mv);

        // Nothing published yet (at boot), so use the single measurement until the window fills
        if (!battery_mv && m_state.Get<AS::battery::millivolts>() == 0)
        {
            battery_mv = std::min(raw_mv, 0xffffu);
        }

        if (battery_mv)
        {
            m_state.Set<AS::battery::millivolts>(static_cast<uint16_t>(*battery_mv));
            m_state.Set<AS::battery::soc>(MillivoltsToSoc(*battery_mv));
        }
    }

    m_state.Set<AS::battery::charging>(charging);

    // Measured on each clock tick, i.e., not in standby mode. Polled until the time is known
    if (cache.Get<AS::clock>() == 0)
    {
        return 1min;
    }

    return std::nullopt;
}
