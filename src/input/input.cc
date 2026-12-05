#include "input.hh"

#include <cstdio>

Input::Input(hal::IGpio& button, hal::ITouch& touch)
    : m_touch(touch)
{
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

    while (m_button_queue.pop(button_state))
    {
        m_on_event({button_state ? EventType::kButtonDown : EventType::kButtonUp, 0, 0});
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
