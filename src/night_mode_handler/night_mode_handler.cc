#include "night_mode_handler.hh"

namespace
{

constexpr uint32_t kSecondsPerHour = 60 * 60;
constexpr uint32_t kSecondsPerDay = 24 * kSecondsPerHour;

} // namespace

NightModeHandler::NightModeHandler(ApplicationState& application_state)
    : m_state(application_state)
    , m_state_listener(
          m_state.AttachListener<AS::clock, AS::timezone, AS::in_motion>(GetNotifier()))
    , m_state_cache(application_state)
{
}

void
NightModeHandler::OnStartup()
{
    m_state_cache.Pull();
}

std::optional<milliseconds>
NightModeHandler::OnActivation()
{
    m_state_cache.Pull();

    RunStateMachine();

    return std::nullopt;
}

bool
NightModeHandler::IsNightTime() const
{
    const auto utc = m_state_cache.Get<AS::clock>();
    if (utc == 0)
    {
        return false;
    }

    const auto local = static_cast<int64_t>(utc) + m_state_cache.Get<AS::timezone>() * 60;
    const auto hour = static_cast<uint32_t>(local % kSecondsPerDay) / kSecondsPerHour;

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

    if (m_state_cache.Get<AS::in_motion>())
    {
        return State::kNightMotion;
    }

    if (night.still_timer->IsExpired())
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

    if (!m_state_cache.Get<AS::in_motion>())
    {
        return State::kNight;
    }

    return kStay;
}


void
NightModeHandler::Enter(NightSleep&)
{
    m_state.Set<AS::bluetooth::enabled>(false);
    m_state.Set<AS::night_mode>(true);
}

NightModeHandler::NightSleep::Next
NightModeHandler::Evaluate(NightSleep&)
{
    // Not on the time, so that it sleeps until picked up also after night time. Still on entry,
    // since Night only goes here while still, and set by the accelerometer handler on motion
    if (m_state_cache.Get<AS::in_motion>())
    {
        if (IsNightTime())
        {
            return State::kNight;
        }

        return State::kDay;
    }

    return kStay;
}

void
NightModeHandler::Exit(NightSleep&)
{
    m_state.Set<AS::night_mode>(false);
    m_state.Set<AS::bluetooth::enabled>(true);
}
