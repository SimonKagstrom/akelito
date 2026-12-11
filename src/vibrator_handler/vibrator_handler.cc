#include "vibrator_handler.hh"

namespace
{

constexpr uint8_t kStrength = 100;

constexpr auto kMessageOn = 150ms;

// About 30 seconds, in case the end of the call is missed
constexpr auto kRingOn = 250ms;

} // namespace

VibratorHandler::VibratorHandler(hal::IPwm& motor,
                                 ApplicationState& application_state,
                                 PostOffice<MSG::AllMessages>& post_office)
    : m_motor(motor)
    , m_state(application_state)
    , m_mailbox(post_office.Subscribe<MSG::incoming_call, MSG::message>(GetNotifier()))
    , m_state_listener(m_state.AttachListener<AS::battery::charging>(GetNotifier()))
{
}

void
VibratorHandler::OnStartup()
{
    m_motor.SetDutyCycle(0);
}

std::optional<milliseconds>
VibratorHandler::OnActivation()
{
    m_motor.SetDutyCycle(0);

    m_mailbox->Collect()
        .On<MSG::incoming_call>([this]() { Vibrate(kRingOn); })
        .On<MSG::message>([this]() { Vibrate(kMessageOn); });

    return std::nullopt;
}

void
VibratorHandler::Vibrate(milliseconds time)
{
    m_motor.SetDutyCycle(kStrength);

    m_timer = StartTimer(time, [this]() {
        m_motor.SetDutyCycle(0);

        return std::nullopt;
    });
}
