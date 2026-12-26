#include "workout_handler.hh"

#include <algorithm>
#include <cmath>

namespace
{

constexpr auto kMetersPerSecondPerKnot = 0.514444f;

float
ToSeconds(milliseconds time)
{
    return static_cast<float>(time.count()) / 1000.0f;
}

} // namespace

WorkoutHandler::WorkoutHandler(ApplicationState& state)
    : m_state(state)
    , m_state_listener(
          m_state.AttachListener<AS::workout::control, AS::gps::status, AS::gps::utc>(*this))
{
}

std::optional<milliseconds>
WorkoutHandler::OnActivation()
{
    RunStateMachine();

    return std::nullopt;
}

uint32_t
WorkoutHandler::ToPace(float meters, milliseconds time)
{
    const auto seconds = ToSeconds(time);

    if (meters * kSlowestPace <= seconds * 1000.0f)
    {
        return 0;
    }

    return static_cast<uint32_t>(std::lround(seconds * 1000.0f / meters));
}

float
WorkoutHandler::EstimateDistance(float straight_line, float speed, milliseconds time)
{
    return std::clamp(speed * ToSeconds(time), straight_line, straight_line * kMaximumDetour);
}


// State machine implementation
void
WorkoutHandler::Enter(Stopped&)
{
    StopTime();
}

WorkoutHandler::Stopped::Next
WorkoutHandler::Evaluate(Stopped&)
{
    if (m_state.Get<AS::workout::control>() == WorkoutControl::kRunning)
    {
        return State::kStarting;
    }

    return kStay;
}

void
WorkoutHandler::Exit(Stopped&)
{
    m_totals = {};
    m_totals.track_generation = m_state.LockWritable<AS::workout::track>()->Clear();
    Publish();
}


void
WorkoutHandler::Enter(Starting&)
{
    m_last_sample = std::nullopt;
    StartTime();
}

WorkoutHandler::Starting::Next
WorkoutHandler::Evaluate(Starting&)
{
    switch (m_state.Get<AS::workout::control>())
    {
    case WorkoutControl::kOff:
        return State::kStopped;
    case WorkoutControl::kPaused:
        return State::kPaused;
    default:
        break;
    }

    if (HasFix())
    {
        return State::kTracking;
    }

    return kStay;
}


void
WorkoutHandler::Enter(Tracking& tracking)
{
    const auto position = m_state.Get<AS::position>()->position;
    const auto now = os::GetTimeStamp();
    const auto offset = OffsetFromStart(position);

    if (m_last_sample)
    {
        // The fix was lost
        m_totals.distance += EstimateDistance(MetersBetween(m_last_sample->position, position),
                                              m_last_sample->speed.value_or(0),
                                              now - m_last_sample->at);
        m_totals.track_generation = m_state.LockWritable<AS::workout::track>()->LineTo(offset);
    }
    else
    {
        // Can have moved while paused
        m_totals.track_generation = m_state.LockWritable<AS::workout::track>()->MoveTo(offset);
    }

    tracking.last_utc = m_state.Get<AS::gps::utc>();
    m_last_sample = {.position = position, .at = now, .speed = std::nullopt};
}

WorkoutHandler::Tracking::Next
WorkoutHandler::Evaluate(Tracking& tracking)
{
    switch (m_state.Get<AS::workout::control>())
    {
    case WorkoutControl::kOff:
        return State::kStopped;
    case WorkoutControl::kPaused:
        return State::kPaused;
    default:
        break;
    }

    if (!HasFix())
    {
        return State::kFixLost;
    }

    HandleSample(tracking);

    return kStay;
}


WorkoutHandler::FixLost::Next
WorkoutHandler::Evaluate(FixLost&)
{
    switch (m_state.Get<AS::workout::control>())
    {
    case WorkoutControl::kOff:
        return State::kStopped;
    case WorkoutControl::kPaused:
        return State::kPaused;
    default:
        break;
    }

    if (HasFix())
    {
        return State::kTracking;
    }

    return kStay;
}


void
WorkoutHandler::Enter(Paused&)
{
    StopTime();
}

WorkoutHandler::Paused::Next
WorkoutHandler::Evaluate(Paused&)
{
    switch (m_state.Get<AS::workout::control>())
    {
    case WorkoutControl::kOff:
        return State::kStopped;
    case WorkoutControl::kRunning:
        return State::kStarting;
    default:
        break;
    }

    return kStay;
}


bool
WorkoutHandler::HasFix() const
{
    return m_state.Get<AS::gps::status>() == GpsStatus::kPositionValid;
}

float
WorkoutHandler::GetSpeed() const
{
    const auto speed = m_state.Get<AS::position>()->speed * kMetersPerSecondPerKnot;

    return speed < kMinimumSpeed ? 0 : speed;
}

void
WorkoutHandler::HandleSample(Tracking& tracking)
{
    // The position can be updated several times a second, but the UTC only with a new speed
    const auto utc = m_state.Get<AS::gps::utc>();
    if (utc == tracking.last_utc)
    {
        return;
    }
    tracking.last_utc = utc;

    const auto now = os::GetTimeStamp();
    const auto time = ToSeconds(now - m_last_sample->at);
    const auto speed = GetSpeed();
    const auto position = m_state.Get<AS::position>()->position;

    m_totals.distance += speed * time;
    // The position drifts when standing still
    if (speed != 0)
    {
        m_totals.track_generation =
            m_state.LockWritable<AS::workout::track>()->LineTo(OffsetFromStart(position));
    }

    // Exponential smoothing, starting from the first speed
    const auto previous = m_last_sample->speed.value_or(speed);
    const auto smoothed =
        previous + (speed - previous) * time / (time + ToSeconds(kPaceTimeConstant));

    m_last_sample = {.position = position, .at = now, .speed = smoothed};
}

PositionOffset
WorkoutHandler::OffsetFromStart(const GpsPosition& position)
{
    if (!m_totals.start)
    {
        m_totals.start = position;
    }

    return OffsetBetween(*m_totals.start, position);
}

void
WorkoutHandler::StartTime()
{
    // First, since it's used by Elapsed()
    m_running_time = {.started_at = os::GetTimeStamp(),
                      .start_steps = m_state.Get<AS::steps>(),
                      .second_timer = nullptr};

    // At whole seconds of the workout time, also after pauses
    const auto to_next_second = [this]() { return 1000ms - Elapsed() % 1000ms; };
    m_running_time->second_timer =
        StartTimer(to_next_second(), [this, to_next_second]() -> std::optional<milliseconds> {
            Publish();

            return to_next_second();
        });
}

void
WorkoutHandler::StopTime()
{
    if (!m_running_time)
    {
        return;
    }

    m_totals.time = Elapsed();
    m_totals.steps = Steps();
    m_running_time = std::nullopt;
    Publish();
}

milliseconds
WorkoutHandler::Elapsed() const
{
    if (!m_running_time)
    {
        return m_totals.time;
    }

    return m_totals.time + (os::GetTimeStamp() - m_running_time->started_at);
}

uint32_t
WorkoutHandler::Steps() const
{
    if (!m_running_time)
    {
        return m_totals.steps;
    }

    return m_totals.steps + (m_state.Get<AS::steps>() - m_running_time->start_steps);
}

void
WorkoutHandler::Publish()
{
    const auto elapsed = Elapsed();
    // The last one is old in the other states
    const auto speed = CurrentState() == State::kTracking ? m_last_sample->speed.value_or(0) : 0;

    auto qw = m_state.CheckoutQueuedWriter<AS::workout::distance,
                                           AS::workout::time,
                                           AS::workout::steps,
                                           AS::workout::pace,
                                           AS::workout::current_pace,
                                           AS::workout::track_generation>();
    qw.Set<AS::workout::distance>(static_cast<uint32_t>(std::lround(m_totals.distance)));
    qw.Set<AS::workout::time>(std::chrono::duration_cast<seconds>(elapsed).count());
    qw.Set<AS::workout::steps>(Steps());
    qw.Set<AS::workout::pace>(ToPace(m_totals.distance, elapsed));
    qw.Set<AS::workout::current_pace>(speed < kMinimumSpeed ? 0 : ToPace(speed, 1s));
    qw.Set<AS::workout::track_generation>(m_totals.track_generation);
}
