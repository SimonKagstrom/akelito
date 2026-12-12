#include "accelerometer_handler.hh"

AccelerometerHandler::AccelerometerHandler(hal::IAccelerometer& accelerometer,
                                           ApplicationState& application_state)
    : m_accelerometer(accelerometer)
    , m_state(application_state)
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
    auto events = m_accelerometer.Process();

    RunStateMachine();

    return std::nullopt;
}


// State machine implementation
void
AccelerometerHandler::Enter(MeasureSteps&)
{
    m_accelerometer.StreamWithMotion(kStepRate, 80, 5, 50ms);
}

AccelerometerHandler::MeasureSteps::Next
AccelerometerHandler::Evaluate(MeasureSteps&)
{
    if (m_state_cache.Pull().Get<AS::night_mode>())
    {
        return State::kNightMode;
    }

    return kStay;
}


void
AccelerometerHandler::Enter(NightMode&)
{
    m_accelerometer.WakeOnMotion(kNightRate, 2, 50ms);
}

AccelerometerHandler::NightMode::Next
AccelerometerHandler::Evaluate(NightMode&)
{
    if (!m_state_cache.Pull().Get<AS::night_mode>())
    {
        return State::kMeasureSteps;
    }

    return kStay;
}
