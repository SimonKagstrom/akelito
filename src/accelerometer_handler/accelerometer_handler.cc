#include "accelerometer_handler.hh"

#include <algorithm>

AccelerometerHandler::AccelerometerHandler(hal::IAccelerometer& accelerometer,
                                           ApplicationState& application_state,
                                           PostOffice<MSG::AllMessages>& post_office)
    : m_accelerometer(accelerometer)
    , m_state(application_state)
    , m_post_office(post_office)
    , m_accelerometer_listener(m_accelerometer.AttachNotifier(GetNotifier()))
    , m_state_listener(m_state.AttachListener<AS::night_mode>(GetNotifier()))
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

    for (const auto& s : events.samples)
    {
        min = {std::min(min.x, s.x), std::min(min.y, s.y), std::min(min.z, s.z)};
        max = {std::max(max.x, s.x), std::max(max.y, s.y), std::max(max.z, s.z)};
    }
    m_last_sample = events.samples.back();

    m_state.Set<AS::in_motion>(max.x - min.x > kMotionRangeMg || max.y - min.y > kMotionRangeMg ||
                               max.z - min.z > kMotionRangeMg);
}


// State machine implementation
void
AccelerometerHandler::Enter(MeasureSteps&)
{
    // Not still until a batch shows it, e.g., after leaving night mode on motion
    m_state.Set<AS::in_motion>(true);
    // Unrelated to the new samples
    m_last_sample = std::nullopt;

    m_accelerometer.Stream(kStepRate, kStepWatermark);
}

AccelerometerHandler::MeasureSteps::Next
AccelerometerHandler::Evaluate(MeasureSteps&)
{
    ProcessEvents(m_accelerometer.Process());

    if (m_state_cache.Pull().Get<AS::night_mode>())
    {
        return State::kNightMode;
    }

    return kStay;
}


void
AccelerometerHandler::Enter(NightMode&)
{
    m_accelerometer.WakeOnMotion(kNightRate, kNightMotionThresholdMg, kNightMotionDuration);
}

AccelerometerHandler::NightMode::Next
AccelerometerHandler::Evaluate(NightMode&)
{
    auto events = m_accelerometer.Process();

    if (!events.failed && events.motion)
    {
        m_state.Set<AS::in_motion>(true);
        m_post_office.Send<MSG::motion_detected>();
    }

    if (!m_state_cache.Pull().Get<AS::night_mode>())
    {
        return State::kMeasureSteps;
    }

    return kStay;
}
