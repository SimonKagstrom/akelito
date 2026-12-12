#include "vibrator_handler.hh"

VibratorHandler::VibratorHandler(hal::IPwm& motor,
                                 ApplicationState& application_state,
                                 PostOffice<MSG::AllMessages>& post_office)
    : m_state(application_state)
    , m_mailbox(post_office.Subscribe<MSG::incoming_call,
                                      MSG::call_ended,
                                      MSG::call_started,
                                      MSG::message>(GetNotifier()))
    , m_state_listener(m_state.AttachListener<AS::battery::charging>(GetNotifier()))
    , m_state_cache(application_state)
    , m_vibration(motor, GetTimerManager())
{
}

void
VibratorHandler::OnStartup()
{
    m_vibration.Stop();
    m_state_cache.Pull();
}

std::optional<milliseconds>
VibratorHandler::OnActivation()
{
    m_mailbox->Collect()
        .On<MSG::incoming_call>([this]() { m_incoming_call = true; })
        .On<MSG::call_ended>([this]() { m_incoming_call = false; })
        .On<MSG::call_started>([this]() { m_incoming_call = false; })
        .On<MSG::message>([this]() { m_pending_message = true; });

    RunStateMachine();

    return std::nullopt;
}


// State machine implementation
VibratorHandler::Idle::Next
VibratorHandler::Evaluate(Idle&)
{
    if (m_incoming_call)
    {
        return State::kIncomingCall;
    }

    if (m_pending_message)
    {
        return State::kMessage;
    }

    auto& co = m_state_cache.Pull();
    if (co.IsChanged<AS::battery::charging>() && co.Get<AS::battery::charging>())
    {
        return State::kCharging;
    }

    return kStay;
}


void
VibratorHandler::Enter(IncomingCall&)
{
    m_vibration.PeriodicVibration(kCallOn, kCallOff, kCallTimeout);
}

VibratorHandler::IncomingCall::Next
VibratorHandler::Evaluate(IncomingCall&)
{
    if (!m_incoming_call)
    {
        return State::kIdle;
    }

    return kStay;
}

void
VibratorHandler::Exit(IncomingCall&)
{
    m_vibration.Stop();
}


void
VibratorHandler::Enter(Message&)
{
    m_pending_message = false;
    m_vibration.VibrateFor(kMessageOn);
}

VibratorHandler::Message::Next
VibratorHandler::Evaluate(Message&)
{
    return State::kIdle;
}


void
VibratorHandler::Enter(Charging&)
{
    m_vibration.VibrateFor(kChargingOn);
}

VibratorHandler::Charging::Next
VibratorHandler::Evaluate(Charging&)
{
    return State::kIdle;
}
