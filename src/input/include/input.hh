#pragma once

#include "application_state.hh"
#include "base_thread.hh"
#include "hal/i_gpio.hh"
#include "hal/i_input.hh"
#include "hal/i_power_control.hh"
#include "hal/i_touch.hh"
#include "input_state_machine_base.hh"

#include <etl/queue_spsc_atomic.h>

// The per-state data
struct InputStateData : InputStateMachineData
{
    struct Armed : InputStateMachineData::Armed
    {
        // The press of the current touch, and the release of the last tap
        std::optional<milliseconds> press_time;
        std::optional<milliseconds> tap_release_time;
    };

    struct Unlocked : InputStateMachineData::Unlocked
    {
        os::TimerHandle lock_timer;
    };

    struct InputDetected : InputStateMachineData::InputDetected
    {
        bool button_pressed {false};
        bool touch_pressed {false};
    };
};

/**
 * Turns the button and touch screen into input events, and handles the screen lock, see
 * input_state_machine.md.
 *
 * While locked, touches are not reported, and a double tap (or the button) unlocks. The touch
 * screen is only suspended while locked in night mode.
 */
class Input : public os::BaseThread,
              public hal::IInput,
              public InputStateMachineBase<InputStateData>
{
public:
    /// A tap is a press released within this
    static constexpr auto kMaxTapDuration = 300ms;
    /// From the release of the first tap to the press of the second
    static constexpr auto kMaxDoubleTapGap = 400ms;
    /// Unlocked without input for this long, the screen is locked
    static constexpr auto kLockTimeout = 5s;

    Input(hal::IGpio& button, hal::WithPowerControl<hal::ITouch>& touch, ApplicationState& state);

    ListenerCookie AttachListener(std::function<void(Event)> on_event) final;

private:
    std::optional<milliseconds> OnActivation() final;

    void SetTouchSuspended(bool suspended);
    void Report(const hal::ITouch::Data& data);
    // Clear screen_locked, before the transition to Unlocked
    void Unlock();
    // Returns true on the release which completes a double tap
    bool IsDoubleTap(Armed& armed, const hal::ITouch::Data& data);

    // State machine implementation
    void Enter(Off&) final;
    Off::Next Evaluate(Off&) final;

    void Enter(Armed&) final;
    Armed::Next Evaluate(Armed&) final;

    void Enter(Unlocked&) final;
    Unlocked::Next Evaluate(Unlocked&) final;

    InputDetected::Next Evaluate(InputDetected&) final;

    hal::WithPowerControl<hal::ITouch>& m_touch;
    ApplicationState& m_state;
    ListenerCookie m_state_listener;

    etl::queue_spsc_atomic<bool, 4> m_button_queue;

    std::function<void(Event)> m_on_event {[](auto) { /* NOP */ }};
    ListenerCookie m_button_listener_cookie;
    ListenerCookie m_touch_listener_cookie;

    // The event offered to the current state, taken by the state which handles it
    const hal::ITouch::Data* m_touch_event {nullptr};
    std::optional<bool> m_button_event;

    bool m_touch_suspended {false};
};
