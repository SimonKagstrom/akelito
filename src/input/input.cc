#include "input.hh"

#include "debug_assert.hh"
#include "reset_device.hh"

#include <cstdio>
#include <utility>

Input::Input(hal::IGpio& button,
             hal::WithPowerControl<hal::ITouch>& touch,
             ApplicationState& state,
             PostOffice<MSG::AllMessages>& post_office)
    : m_touch(touch)
    , m_state(state)
    , m_post_office(post_office)
    , m_state_listener(m_state.AttachListener<AS::screen_locked, AS::standby_mode>(GetNotifier()))
    , m_mailbox(post_office.Subscribe<MSG::turned_face_up>(GetNotifier()))
{
    m_button_listener_cookie = button.AttachIrqListener([this](bool state) {
        m_button_queue.push(state);
        Awake();
    });

    m_touch_listener_cookie = touch.AttachIrqListener([this]() { AwakeFromIsr(); });
    // A double tap is waited for in the touch screen's own low-power scan
    debug_assert(m_touch_listener_cookie && "The touch screen needs an interrupt");
}

std::optional<milliseconds>
Input::OnActivation()
{
    // State changes, e.g., standby mode or the lock timer
    RunStateMachine();

    // Then each event, in order. Those not taken by a state are dropped
    m_mailbox->Collect().On<MSG::turned_face_up>([this]() {
        m_face_up_event = true;
        RunStateMachine();
        m_face_up_event = false;
    });

    bool button_state;
    while (m_button_queue.pop(button_state))
    {
        UpdateResetTimer(button_state);

        m_button_event = button_state;
        RunStateMachine();
        m_button_event = std::nullopt;
    }

    if (!m_touch_suspended)
    {
        for (const auto& data : m_touch.GetActiveTouchData())
        {
            m_touch_event = &data;
            RunStateMachine();
            m_touch_event = nullptr;
        }
    }

    return std::nullopt;
}

void
Input::UpdateResetTimer(bool button_pressed)
{
    if (!button_pressed)
    {
        m_reset_timer = nullptr;
        return;
    }

    m_reset_timer = StartTimer(kResetHoldTime, []() {
        printf("Button held, resetting\n");
        os::ResetDevice();

        return std::nullopt;
    });
}

void
Input::SetTouchSuspended(bool suspended)
{
    if (suspended == m_touch_suspended)
    {
        return;
    }

    if (suspended)
    {
        m_touch.Suspend();
    }
    else
    {
        m_touch.Resume();
    }
    m_touch_suspended = suspended;
}

void
Input::Send(hal::IInput::EventType type, uint16_t x, uint16_t y)
{
    m_post_office.Send<MSG::input_event>({{.type = type, .x = x, .y = y}});
}

void
Input::Report(const hal::ITouch::Data& data)
{
    using EventType = hal::IInput::EventType;

    auto type = EventType::kTouchDown;

    if (!data.pressed)
    {
        type = EventType::kTouchUp;
    }
    else if (data.was_pressed)
    {
        type = EventType::kTouchMove;
    }
    Send(type, data.x, data.y);
}

void
Input::Unlock()
{
    m_state.Set<AS::screen_locked>(false);
}

bool
Input::IsDoubleTap(Armed& armed, const hal::ITouch::Data& data)
{
    const auto now = os::GetTimeStamp();

    if (data.pressed)
    {
        if (!data.was_pressed)
        {
            armed.press_time = now;
        }
        return false;
    }

    // Released. A press from before Armed is not a tap
    auto press_time = std::exchange(armed.press_time, std::nullopt);
    if (!press_time || now - *press_time > kMaxTapDuration)
    {
        armed.tap_release_time = std::nullopt;
        return false;
    }

    if (armed.tap_release_time && *press_time - *armed.tap_release_time <= kMaxDoubleTapGap)
    {
        armed.tap_release_time = std::nullopt;
        return true;
    }

    armed.tap_release_time = now;
    return false;
}


// State machine implementation
void
Input::Enter(Off&)
{
    SetTouchSuspended(true);
}

Input::Off::Next
Input::Evaluate(Off&)
{
    if (!m_state.Get<AS::screen_locked>())
    {
        return State::kUnlocked;
    }

    // A press is dropped, the release unlocks
    if (auto button = std::exchange(m_button_event, std::nullopt); button && !*button)
    {
        Unlock();
        return State::kUnlocked;
    }

    if constexpr (kDoubleTapUnlock)
    {
        if (std::exchange(m_face_up_event, false) && !m_state.Get<AS::standby_mode>())
        {
            return State::kArmed;
        }
    }

    return kStay;
}


void
Input::Enter(Armed& armed)
{
    m_state.Set<AS::screen_touch_unlock_armed>(true);
    SetTouchSuspended(false);
    m_touch.SetLowPowerMode(true);

    // Cancelled with the state data when Armed is left
    armed.timer = StartTimer(kArmedTimeout, [this, &armed]() {
        armed.timed_out = true;
        // The timers expire after OnActivation()
        Awake();

        return std::nullopt;
    });
}

Input::Armed::Next
Input::Evaluate(Armed& armed)
{
    // Only entered at startup then
    if constexpr (!kDoubleTapUnlock)
    {
        return State::kOff;
    }

    if (!m_state.Get<AS::screen_locked>())
    {
        return State::kUnlocked;
    }
    if (armed.timed_out || m_state.Get<AS::standby_mode>())
    {
        return State::kOff;
    }
    if (std::exchange(m_face_up_event, false))
    {
        // Restarts the timer
        return State::kArmed;
    }

    if (auto button = std::exchange(m_button_event, std::nullopt); button && !*button)
    {
        Unlock();
        return State::kUnlocked;
    }

    if (auto touch = std::exchange(m_touch_event, nullptr); touch && IsDoubleTap(armed, *touch))
    {
        Unlock();
        return State::kUnlocked;
    }

    return kStay;
}

void
Input::Exit(Armed&)
{
    m_state.Set<AS::screen_touch_unlock_armed>(false);
}


void
Input::Enter(Unlocked& unlocked)
{
    SetTouchSuspended(false);
    // Fails if the touch screen sleeps, but is then retried here after the first touch
    m_touch.SetLowPowerMode(false);

    // Cancelled with the state data when Unlocked is left
    unlocked.lock_timer = StartTimer(kLockTimeout, [this]() {
        m_state.Set<AS::screen_locked>(true);

        return std::nullopt;
    });
}

Input::Unlocked::Next
Input::Evaluate(Unlocked&)
{
    if (m_state.Get<AS::screen_locked>())
    {
        if (!kDoubleTapUnlock || m_state.Get<AS::standby_mode>())
        {
            return State::kOff;
        }
        return State::kArmed;
    }

    // Left for InputDetected to report
    if (m_button_event || m_touch_event)
    {
        return State::kInputDetected;
    }

    return kStay;
}


Input::InputDetected::Next
Input::Evaluate(InputDetected& input)
{
    if (m_state.Get<AS::screen_locked>())
    {
        return State::kUnlocked;
    }

    if (auto button = std::exchange(m_button_event, std::nullopt); button)
    {
        Send(*button ? hal::IInput::EventType::kButtonDown : hal::IInput::EventType::kButtonUp);
        input.button_pressed = *button;
    }

    if (auto touch = std::exchange(m_touch_event, nullptr); touch)
    {
        Report(*touch);
        input.touch_pressed = touch->pressed;
    }

    if (!input.button_pressed && !input.touch_pressed)
    {
        // Restarts the lock timer
        return State::kUnlocked;
    }

    return kStay;
}
