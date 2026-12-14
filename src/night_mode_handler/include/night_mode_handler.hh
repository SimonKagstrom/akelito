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
        // AS::clock in night mode, i.e., before it's updated
        uint32_t clock {0};
    };
};

/**
 * @brief Decides when to enter night mode, which saves power over the night
 *
 * At night time, night mode (AS::night_mode, with Bluetooth disabled) is entered when the watch
 * has been still for a while, and left when it moves.
 */
class NightModeHandler
    : public PooledThreadBase
    , public NightModeHandlerStateMachineBase<NightModeHandlerData>
{
public:
    // Night time in local time, [start, end)
    static constexpr uint32_t kNightStartHour = 21;
    static constexpr uint32_t kNightEndHour = 6;

    // Still for this long at night time before night mode is entered
    static constexpr milliseconds kStillTimeout = 5min;

    // The longest wait for the clock to be updated when night mode is left
    static constexpr milliseconds kWakingUpTimeout = 100ms;

    explicit NightModeHandler(ApplicationState& application_state);

    // False while the time is unknown
    bool IsNightTime() const;

private:
    std::optional<milliseconds> OnActivation() final;

    // State machine implementation
    Day::Next Evaluate(Day&) final;

    void Enter(Night&) final;
    Night::Next Evaluate(Night&) final;

    NightMotion::Next Evaluate(NightMotion&) final;

    void Enter(NightSleep&) final;
    NightSleep::Next Evaluate(NightSleep&) final;

    void Enter(WakingUp&) final;
    WakingUp::Next Evaluate(WakingUp&) final;

    ApplicationState& m_state;

    ListenerCookie m_state_listener;
};
