#pragma once

#include "application_state.hh"
#include "hal/i_gpio.hh"
#include "hal/i_voltmeter.hh"
#include "pooled_thread_base.hh"

#include <array>
#include <cstdint>

/// Measures the battery voltage and state of charge, and tracks the charger
class BatteryMonitor : public PooledThreadBase
{
public:
    /// Measurements in the moving average, i.e., minutes since measured on each clock tick
    static constexpr auto kAverageSamples = 5u;

    /**
     * @brief Construct the monitor
     *
     * @param battery_voltage the voltmeter on the battery divider
     * @param divider_ratio the battery voltage over the measured voltage
     * @param charging_on active while the charger is connected
     * @param charging_done active when charging is complete, which ends the charging state
     * @param state the application state, for the battery and charging values
     */
    BatteryMonitor(hal::IVoltmeter& battery_voltage,
                   uint32_t divider_ratio,
                   hal::IGpio& charging_on,
                   hal::IGpio& charging_done,
                   ApplicationState& state);

    /**
     * @brief Convert a resting single-cell LiPo voltage to a state of charge
     *
     * @param millivolts the battery voltage
     * @return the state of charge in percent, 0..100
     */
    static uint8_t MillivoltsToSoc(uint32_t millivolts);

private:
    std::optional<milliseconds> OnActivation() final;

    /// Add a measurement, and return the average once the window is full
    std::optional<uint32_t> AddSample(uint32_t millivolts);

    void ResetAverage();

    hal::IVoltmeter& m_battery_voltage;
    hal::IGpio& m_charging_on;
    hal::IGpio& m_charging_done;

    ApplicationState& m_state;
    ApplicationState::PartialReadOnlyCache<AS::clock, AS::standby_mode> m_state_cache;

    ListenerCookie m_charging_listener;
    ListenerCookie m_charging_done_listener;
    ListenerCookie m_clock_listener;
    ListenerCookie m_standby_mode_listener;

    const uint32_t m_divider_ratio;

    std::array<uint16_t, kAverageSamples> m_samples {};
    uint8_t m_sample_count {0};
    uint8_t m_next_sample {0};
    bool m_charging {false};
};
