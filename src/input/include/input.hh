#pragma once

#include "application_state.hh"
#include "base_thread.hh"
#include "hal/i_gpio.hh"
#include "hal/i_input.hh"
#include "hal/i_power_control.hh"
#include "hal/i_touch.hh"

#include <etl/queue_spsc_atomic.h>

// Turns the button and touch screen into input events. The touch screen is suspended while locked
class Input : public os::BaseThread, public hal::IInput
{
public:
    Input(hal::IGpio& button, hal::WithPowerControl<hal::ITouch>& touch, ApplicationState& state);

    ListenerCookie AttachListener(std::function<void(Event)> on_event) final;

private:
    std::optional<milliseconds> OnActivation() final;

    hal::WithPowerControl<hal::ITouch>& m_touch;
    ApplicationState& m_state;

    etl::queue_spsc_atomic<bool, 4> m_button_queue;

    std::function<void(Event)> m_on_event {[](auto) { /* NOP */ }};
    ListenerCookie m_button_listener_cookie;
    ListenerCookie m_touch_listener_cookie;
    ListenerCookie m_state_listener;

    std::optional<milliseconds> m_poll_interval {std::nullopt};
    bool m_touch_suspended {false};
};
