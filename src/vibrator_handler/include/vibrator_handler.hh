#pragma once

#include "application_state.hh"
#include "hal/i_pwm.hh"
#include "messages.hh"
#include "pooled_thread_base.hh"
#include "post_office.hh"
#include "vibration.hh"
#include "vibration_handler_state_machine_base.hh"

#include <memory>

/// Vibrates on incoming calls (until answered/ended), messages and when the charger is connected
class VibratorHandler : public PooledThreadBase,
                        public VibrationHandlerStateMachineBase<VibratorHandler>
{
public:
    // Incoming calls: On and off periodically, until answered/ended or the timeout
    static constexpr auto kCallOn = 250ms;
    static constexpr auto kCallOff = 1s;
    static constexpr auto kCallTimeout = 5100ms;

    static constexpr auto kMessageOn = 250ms;
    static constexpr auto kChargingOn = 100ms;

    VibratorHandler(hal::IPwm& motor,
                    ApplicationState& application_state,
                    PostOffice<MSG::AllMessages>& post_office);

private:
    friend VibrationHandlerStateMachineBase;

    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    // State machine implementation
    void Enter(IncomingCall&);
    void Enter(Message&);
    void Enter(Charging&);

    Idle::Next Evaluate(Idle&);
    IncomingCall::Next Evaluate(IncomingCall&);
    Message::Next Evaluate(Message&);
    Charging::Next Evaluate(Charging&);

    void Exit(IncomingCall&);

    ApplicationState& m_state;

    std::unique_ptr<Mailbox<MSG::AllMessages>> m_mailbox;
    ListenerCookie m_state_listener;

    ApplicationState::PartialReadOnlyCache<AS::battery::charging> m_state_cache;

    Vibration m_vibration;

    bool m_pending_message {false};
    bool m_incoming_call {false};
};
