#pragma once

#include "application_state.hh"
#include "hal/i_gpio.hh"
#include "hal/i_uart.hh"
#include "nmea_parser.hh"
#include "pooled_thread_base.hh"
#include "power_lock.hh"

/**
 * Powers the GPS while AS::gps::enabled is set, and provides the position, status and UTC from
 * its NMEA data.
 *
 * AS::gps::status is kSilent until the GPS sends something, then kNoFix until there's a position.
 */
class GpsReader : public PooledThreadBase
{
public:
    /// The GPS sends its data every second
    static constexpr auto kDataTimeout = 5s;
    static constexpr auto kFixTimeout = 5s;

    /**
     * @brief Construct the reader
     *
     * @param uart the UART of the GPS, only resumed while the GPS is powered
     * @param power the power switch of the GPS, active when on
     * @param state the application state
     */
    GpsReader(hal::WithPowerControl<hal::IUart>& uart, hal::IGpio& power, ApplicationState& state);

private:
    std::optional<milliseconds> OnActivation() final;

    void PowerOn();
    void PowerOff();
    void ReadData();
    void Publish(const hal::RawGpsData& data);

    UniquePowerLock<hal::IUart> m_uart_power;
    hal::IGpio& m_power;
    ApplicationState& m_state;

    ListenerCookie m_state_listener;
    // Held while the GPS is on
    PowerLockHandle<hal::IUart> m_uart;
    ListenerCookie m_uart_listener;

    os::TimerHandle m_data_timer;
    os::TimerHandle m_fix_timer;

    NmeaParser m_parser;
};
