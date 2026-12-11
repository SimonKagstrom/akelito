#include "input.hh"

#include <cstdio>

Input::Input(hal::IGpio& button, hal::WithPowerControl<hal::ITouch>& touch, ApplicationState& state)
    : m_touch(touch)
    , m_state(state)
{
    m_state_listener = m_state.AttachListener<AS::screen_locked>(GetNotifier());

    m_button_listener_cookie = button.AttachIrqListener([this](bool state) {
        m_button_queue.push(state);
        Awake();
    });

    m_touch_listener_cookie = touch.AttachIrqListener([this]() { AwakeFromIsr(); });
    if (!m_touch_listener_cookie)
    {
        // Without IRQ support, poll the touch screen
        m_poll_interval = 50ms;
        printf("Warning: touch screen will be polled\n");
    }
}

ListenerCookie
Input::AttachListener(std::function<void(Event)> on_event)
{
    m_on_event = std::move(on_event);

    return ListenerCookie([this]() { m_on_event = [](auto) { /* NOP */ }; });
}

std::optional<milliseconds>
Input::OnActivation()
{
    bool button_state;

    auto screen_locked = m_state.Get<AS::screen_locked>();

    while (m_button_queue.pop(button_state))
    {
        // Pass on if the screen isn't locked
        if (!screen_locked)
        {
            m_on_event({button_state ? EventType::kButtonDown : EventType::kButtonUp, 0, 0});
        }
        // Key release - unlock the screen
        if (button_state == false)
        {
            m_state.Set<AS::screen_locked>(false);
            // The next button press will count
            screen_locked = false;
        }
    }

    if (screen_locked != m_touch_suspended)
    {
        if (screen_locked)
        {
            m_touch.Suspend();
        }
        else
        {
            m_touch.Resume();
        }
        m_touch_suspended = screen_locked;
    }

    if (m_touch_suspended)
    {
        // Woken by the button or an unlock
        return std::nullopt;
    }

    for (const auto& data : m_touch.GetActiveTouchData())
    {
        auto type = EventType::kTouchDown;

        if (!data.pressed)
        {
            type = EventType::kTouchUp;
        }
        else if (data.was_pressed)
        {
            type = EventType::kTouchMove;
        }
        m_on_event({type, data.x, data.y});
    }

    return m_poll_interval;
}
