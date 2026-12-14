#pragma once

#include "application_state.hh"
#include "hal/i_gpio.hh"
#include "hal/i_voltmeter.hh"
#include "pooled_thread_base.hh"

#include <cstdint>

/// Measures the battery voltage and state of charge, and tracks the charger
class BatteryMonitor : public PooledThreadBase
{
public:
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

    hal::IVoltmeter& m_battery_voltage;
    hal::IGpio& m_charging_on;
    hal::IGpio& m_charging_done;

    ApplicationState& m_state;

    ListenerCookie m_charging_listener;
    ListenerCookie m_charging_done_listener;
    ListenerCookie m_clock_listener;

    const uint32_t m_divider_ratio;
};
