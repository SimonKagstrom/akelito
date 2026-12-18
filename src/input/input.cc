#include "input.hh"

#include <cstdio>
#include <utility>

Input::Input(hal::IGpio& button, hal::WithPowerControl<hal::ITouch>& touch, ApplicationState& state)
    : m_touch(touch)
    , m_state(state)
{
    m_state_listener = m_state.AttachListener<AS::screen_locked, AS::night_mode>(GetNotifier());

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

    // Locked, the touch screen waits for a double tap in its own low-power scan. Not at night, nor
    // if it has to be polled, which would keep the CPU busy
    auto suspend = screen_locked && (m_state.Get<AS::night_mode>() || m_poll_interval);
    if (suspend != m_touch_suspended)
    {
        if (suspend)
        {
            m_touch.Suspend();
        }
        else
        {
            m_touch.Resume();
        }
        m_touch_suspended = suspend;
    }

    if (!screen_locked)
    {
        // A tap from before doesn't count towards the next unlock
        m_press_time = std::nullopt;
        m_tap_release_time = std::nullopt;
    }

    if (m_touch_suspended)
    {
        // Woken by the button, an unlock or a state change
        return std::nullopt;
    }

    const auto now = os::GetTimeStamp();
    for (const auto& data : m_touch.GetActiveTouchData())
    {
        if (screen_locked)
        {
            // The rest of the batch is dropped too, since it belongs to the locked screen
            if (IsDoubleTap(data, now))
            {
                m_state.Set<AS::screen_locked>(false);
            }
            continue;
        }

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

bool
Input::IsDoubleTap(const hal::ITouch::Data& data, milliseconds now)
{
    if (data.pressed)
    {
        if (!data.was_pressed)
        {
            m_press_time = now;
        }
        return false;
    }

    // Released. A press from before the lock is not a tap
    auto press_time = std::exchange(m_press_time, std::nullopt);
    if (!press_time || now - *press_time > kMaxTapDuration)
    {
        m_tap_release_time = std::nullopt;
        return false;
    }

    if (m_tap_release_time && *press_time - *m_tap_release_time <= kMaxDoubleTapGap)
    {
        m_tap_release_time = std::nullopt;
        return true;
    }

    m_tap_release_time = now;
    return false;
}
