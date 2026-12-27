#include "night_mode_handler.hh"

#include "local_time.hh"

NightModeHandler::NightModeHandler(ApplicationState& application_state)
    : m_state(application_state)
    , m_state_listener(
          m_state.AttachListener<AS::clock, AS::timezone, AS::in_motion, AS::ota::active>(
              GetNotifier()))
{
}

std::optional<milliseconds>
NightModeHandler::OnActivation()
{
    RunStateMachine();

    return std::nullopt;
}

bool
NightModeHandler::IsNightTime() const
{
    const auto utc = m_state.Get<AS::clock>();
    if (utc == 0)
    {
        return false;
    }

    const auto hour = ToLocalTime(utc, m_state.Get<AS::timezone>()).Hour();

    return hour >= kNightStartHour || hour < kNightEndHour;
}


// State machine implementation
NightModeHandler::Day::Next
NightModeHandler::Evaluate(Day&)
{
    if (IsNightTime())
    {
        return State::kNight;
    }

    return kStay;
}


void
NightModeHandler::Enter(Night& night)
{
    night.still_timer = StartTimer(kStillTimeout);
}

NightModeHandler::Night::Next
NightModeHandler::Evaluate(Night& night)
{
    if (!IsNightTime())
    {
        return State::kDay;
    }

    if (m_state.Get<AS::in_motion>())
    {
        return State::kNightMotion;
    }

    // Updates are over Bluetooth
    if (night.still_timer->IsExpired() && !m_state.Get<AS::ota::active>())
    {
        return State::kNightSleep;
    }

    return kStay;
}


NightModeHandler::NightMotion::Next
NightModeHandler::Evaluate(NightMotion&)
{
    if (!IsNightTime())
    {
        return State::kDay;
    }

    if (!m_state.Get<AS::in_motion>())
    {
        return State::kNight;
    }

    return kStay;
}


void
NightModeHandler::Enter(NightSleep&)
{
    m_state.Set<AS::bluetooth::enabled>(false);
    m_state.Set<AS::standby_mode>(true);
}

NightModeHandler::NightSleep::Next
NightModeHandler::Evaluate(NightSleep&)
{
    // Not on the time, so that it sleeps until picked up also after night time. Still on entry,
    // since Night only goes here while still, and set by the accelerometer handler on motion
    if (m_state.Get<AS::in_motion>())
    {
        return State::kWakingUp;
    }

    return kStay;
}


void
NightModeHandler::Enter(WakingUp& waking_up)
{
    // Before leaving standby mode, since the clock is updated then
    waking_up.clock = m_state.Get<AS::clock>();
    waking_up.timeout = StartTimer(kWakingUpTimeout);

    m_state.Set<AS::standby_mode>(false);
    m_state.Set<AS::bluetooth::enabled>(true);
}

NightModeHandler::WakingUp::Next
NightModeHandler::Evaluate(WakingUp& waking_up)
{
    if (m_state.Get<AS::clock>() == waking_up.clock && !waking_up.timeout->IsExpired())
    {
        return kStay;
    }

    if (IsNightTime())
    {
        return State::kNight;
    }

    return State::kDay;
}
