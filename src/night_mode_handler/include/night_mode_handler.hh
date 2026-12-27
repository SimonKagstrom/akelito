#pragma once

#include "application_state.hh"
#include "night_mode_handler_state_machine_base.hh"
#include "pooled_thread_base.hh"

struct NightModeHandlerData : NightModeHandlerStateMachineData
{
    struct Night : NightModeHandlerStateMachineData::Night
    {
        // Started on entry, and cancelled when the state is left. Expired when still for
        // kStillTimeout
        os::TimerHandle still_timer;
    };

    struct WakingUp : NightModeHandlerStateMachineData::WakingUp
    {
        os::TimerHandle timeout;
        // AS::clock in standby mode, i.e., before it's updated
        uint32_t clock {0};
    };
};

/**
 * @brief Decides when to enter standby mode at night, which saves power over the night
 *
 * At night time, standby mode (AS::standby_mode, with Bluetooth disabled) is entered when the
 * watch has been still for a while, and left when it moves.
 */
class NightModeHandler
    : public PooledThreadBase,
      public NightModeHandlerStateMachineBase<NightModeHandler, NightModeHandlerData>
{
public:
    // Night time in local time, [start, end)
    static constexpr uint32_t kNightStartHour = 21;
    static constexpr uint32_t kNightEndHour = 6;

    // Still for this long at night time before standby mode is entered
    static constexpr milliseconds kStillTimeout = 5min;

    // The longest wait for the clock to be updated when standby mode is left
    static constexpr milliseconds kWakingUpTimeout = 100ms;

    explicit NightModeHandler(ApplicationState& application_state);

    // False while the time is unknown
    bool IsNightTime() const;

private:
    friend NightModeHandlerStateMachineBase;

    std::optional<milliseconds> OnActivation() final;

    // State machine implementation
    Day::Next Evaluate(Day&);

    void Enter(Night&);
    Night::Next Evaluate(Night&);

    NightMotion::Next Evaluate(NightMotion&);

    void Enter(NightSleep&);
    NightSleep::Next Evaluate(NightSleep&);

    void Enter(WakingUp&);
    WakingUp::Next Evaluate(WakingUp&);

    ApplicationState& m_state;

    ListenerCookie m_state_listener;
};
