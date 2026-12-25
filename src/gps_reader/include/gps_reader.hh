#pragma once

#include "application_state.hh"
#include "gps_reader_state_machine_base.hh"
#include "hal/i_gpio.hh"
#include "hal/i_uart.hh"
#include "nmea_parser.hh"
#include "pooled_thread_base.hh"
#include "power_lock.hh"

struct GpsReaderData : GpsReaderStateMachineData
{
    struct Lingering : GpsReaderStateMachineData::Lingering
    {
        os::TimerHandle timeout;
    };
};

/**
 * Powers the GPS while AS::gps::enabled is set, and provides the position, status and UTC from
 * its NMEA data.
 *
 * AS::gps::status is kSilent until the GPS sends something, then kNoFix until there's a position.
 *
 * The GPS is left on for kLingerTime when it's disabled, to quickly get a fix if it's enabled again.
 * The status is kSilent meanwhile.
 *
 * When the GPS starts sending, it gets the time and the last fix (AS::gps::last_fix) as hints for
 * a faster fix. The last fix is saved when the GPS is turned off, if there was one.
 */
class GpsReader : public PooledThreadBase, public GpsReaderStateMachineBase<GpsReader, GpsReaderData>
{
public:
    /// The GPS sends its data every second
    static constexpr auto kDataTimeout = 5s;
    static constexpr auto kFixTimeout = 5s;
    static constexpr auto kLingerTime = 1min;

    /// The last fix might be from elsewhere, but the visible satellites hardly differ within this
    static constexpr float kHintPositionAccuracy = 50'000;
    /// AS::clock is only updated every minute
    static constexpr auto kHintTimeOffset = 30s;
    static constexpr float kHintTimeAccuracy = 60;

    /**
     * @brief Construct the reader
     *
     * @param uart the UART of the GPS, only resumed while the GPS is powered
     * @param power the power switch of the GPS, active when on
     * @param state the application state
     */
    GpsReader(hal::WithPowerControl<hal::IUart>& uart, hal::IGpio& power, ApplicationState& state);

private:
    friend GpsReaderStateMachineBase;

    std::optional<milliseconds> OnActivation() final;

    // State machine implementation
    void Enter(Off&);
    Off::Next Evaluate(Off&);
    void Exit(Off&);

    void Enter(Silent&);
    Silent::Next Evaluate(Silent&);

    void Enter(SendingHint&);
    SendingHint::Next Evaluate(SendingHint&);

    void Enter(NoFix&);
    NoFix::Next Evaluate(NoFix&);

    void Enter(Fix&);
    Fix::Next Evaluate(Fix&);

    void Enter(Lingering& lingering);
    Lingering::Next Evaluate(Lingering& lingering);

    bool IsEnabled() const;
    // Received during the last kDataTimeout / kFixTimeout
    bool HasData() const;
    bool HasPosition() const;

    void ReadData();
    void Publish(const hal::RawGpsData& data);
    void SendHint();
    void SaveFix();

    UniquePowerLock<hal::IUart> m_uart_power;
    hal::IGpio& m_power;
    ApplicationState& m_state;

    ListenerCookie m_state_listener;
    // Held while the GPS is on
    PowerLockHandle<hal::IUart> m_uart;
    ListenerCookie m_uart_listener;

    // Restarted when data and positions are received, regardless of the state
    os::TimerHandle m_data_timer;
    os::TimerHandle m_fix_timer;
    // Since powered on
    bool m_had_fix {false};

    NmeaParser m_parser;
};
