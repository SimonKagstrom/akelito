#include "accelerometer_handler.hh"

#include "local_time.hh"

#include <algorithm>

extern "C"
{
#include "stepcount.h"
}

namespace
{

// The step counter is tuned for it
static_assert(AccelerometerHandler::kStepRate == hal::IAccelerometer::Rate::k12_5Hz);

// The step counter input, with 8192 = 1g, from milli-g
int
ToStepcountMagnitudeSquared(const hal::IAccelerometer::Sample& s)
{
    const auto x = s.x * 8192 / 1000;
    const auto y = s.y * 8192 / 1000;
    const auto z = s.z * 8192 / 1000;

    // At most 3 * 16384^2 at +-2g, so no overflow
    return x * x + y * y + z * z;
}

} // namespace

AccelerometerHandler::AccelerometerHandler(hal::IAccelerometer& accelerometer,
                                           ApplicationState& application_state,
                                           PostOffice<MSG::AllMessages>& post_office)
    : m_accelerometer(accelerometer)
    , m_state(application_state)
    , m_post_office(post_office)
    , m_accelerometer_listener(m_accelerometer.AttachNotifier(GetNotifier()))
    , m_state_listener(m_state.AttachListener<AS::standby_mode>(GetNotifier()))
    , m_state_cache(application_state)
{
}

void
AccelerometerHandler::OnStartup()
{
    m_state_cache.Pull();
}

std::optional<milliseconds>
AccelerometerHandler::OnActivation()
{
    RunStateMachine();

    return std::nullopt;
}

void
AccelerometerHandler::ProcessEvents(const hal::IAccelerometer::Events& events)
{
    if (events.samples.empty())
    {
        return;
    }

    // From the previous batch, so that a change between the batches isn't lost
    auto min = m_last_sample.value_or(events.samples.front());
    auto max = min;
    uint32_t steps = 0;

    for (const auto& s : events.samples)
    {
        min = {std::min(min.x, s.x), std::min(min.y, s.y), std::min(min.z, s.z)};
        max = {std::max(max.x, s.x), std::max(max.y, s.y), std::max(max.z, s.z)};

        // One sample at a time, at the 12.5 Hz it's tuned for
        steps += stepcount_new(ToStepcountMagnitudeSquared(s));
    }
    m_last_sample = events.samples.back();

    if (steps > 0)
    {
        auto qw = m_state.CheckoutQueuedWriter<AS::steps, AS::steps_since_midnight>();

        qw.Set<AS::steps>(m_state.Get<AS::steps>() + steps);
        qw.Set<AS::steps_since_midnight>(m_state.Get<AS::steps_since_midnight>() + steps);
    }

    m_state.Set<AS::in_motion>(max.x - min.x > kMotionRangeMg || max.y - min.y > kMotionRangeMg ||
                               max.z - min.z > kMotionRangeMg);
}


// State machine implementation
void
AccelerometerHandler::Enter(ResetSteps&)
{
    m_state.Set<AS::steps_since_midnight>(0);
}

AccelerometerHandler::ResetSteps::Next
AccelerometerHandler::Evaluate(ResetSteps&)
{
    return State::kMeasureSteps;
}


void
AccelerometerHandler::Enter(MeasureSteps&)
{
    // Not still until a batch shows it, e.g., after leaving standby mode on motion
    m_state.Set<AS::in_motion>(true);
    // Unrelated to the new samples
    m_last_sample = std::nullopt;
    stepcount_init();

    m_accelerometer.Stream(kStepRate, kStepWatermark, kFaceUp);
}

AccelerometerHandler::MeasureSteps::Next
AccelerometerHandler::Evaluate(MeasureSteps&)
{
    const auto events = m_accelerometer.Process();

    ProcessEvents(events);
    if (events.turned_face_up)
    {
        m_post_office.Send<MSG::turned_face_up>();
    }

    // In standby mode, the first batch after it sends them instead. Not when the clock is adjusted
    // back over the boundary, since that period has been sent already
    const auto period = m_state.Get<AS::clock>() / kSendStepsIntervalSeconds;
    if (period != m_send_steps_period && period + 1 != m_send_steps_period)
    {
        const auto steps = m_state.Get<AS::steps>();

        // From the period that ended. Zero, i.e., unknown, for those before the clock was
        m_post_office.Send<MSG::send_steps>(
            {.steps = steps - m_sent_steps,
             .utc = m_send_steps_period * kSendStepsIntervalSeconds});
        m_send_steps_period = period;
        m_sent_steps = steps;
    }

    // Also when the time becomes known, i.e., from day 0
    const auto day = ToLocalTime(m_state.Get<AS::clock>(), m_state.Get<AS::timezone>()).day;
    if (day != m_day)
    {
        m_day = day;
        return State::kResetSteps;
    }

    if (m_state_cache.Pull().Get<AS::standby_mode>())
    {
        return State::kStandbyMode;
    }

    return kStay;
}


void
AccelerometerHandler::Enter(StandbyMode&)
{
    m_accelerometer.WakeOnMotion(kStandbyRate, kStandbyMotionThresholdMg, kStandbyMotionDuration);
}

AccelerometerHandler::StandbyMode::Next
AccelerometerHandler::Evaluate(StandbyMode&)
{
    auto events = m_accelerometer.Process();

    if (!events.failed && events.motion)
    {
        m_state.Set<AS::in_motion>(true);
        m_post_office.Send<MSG::motion_detected>();
    }

    if (!m_state_cache.Pull().Get<AS::standby_mode>())
    {
        return State::kMeasureSteps;
    }

    return kStay;
}
