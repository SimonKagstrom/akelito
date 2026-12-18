#pragma once

#include "application_state.hh"
#include "base_thread.hh"
#include "hal/i_gpio.hh"
#include "hal/i_input.hh"
#include "hal/i_power_control.hh"
#include "hal/i_touch.hh"

#include <etl/queue_spsc_atomic.h>

/**
 * Turns the button and touch screen into input events.
 *
 * While locked, touches are not reported, and a double tap (or the button) unlocks. The touch
 * screen is then only suspended in night mode, or if it would have to be polled.
 */
class Input : public os::BaseThread, public hal::IInput
{
public:
    /// A tap is a press released within this
    static constexpr auto kMaxTapDuration = 300ms;
    /// From the release of the first tap to the press of the second
    static constexpr auto kMaxDoubleTapGap = 400ms;

    Input(hal::IGpio& button, hal::WithPowerControl<hal::ITouch>& touch, ApplicationState& state);

    ListenerCookie AttachListener(std::function<void(Event)> on_event) final;

private:
    std::optional<milliseconds> OnActivation() final;

    // While locked. Returns true on the release which completes a double tap
    bool IsDoubleTap(const hal::ITouch::Data& data, milliseconds now);

    hal::WithPowerControl<hal::ITouch>& m_touch;
    ApplicationState& m_state;

    etl::queue_spsc_atomic<bool, 4> m_button_queue;

    std::function<void(Event)> m_on_event {[](auto) { /* NOP */ }};
    ListenerCookie m_button_listener_cookie;
    ListenerCookie m_touch_listener_cookie;
    ListenerCookie m_state_listener;

    std::optional<milliseconds> m_poll_interval {std::nullopt};
    // While locked: the press of the current touch, and the release of the last tap
    std::optional<milliseconds> m_press_time;
    std::optional<milliseconds> m_tap_release_time;
    bool m_touch_suspended {false};
};
