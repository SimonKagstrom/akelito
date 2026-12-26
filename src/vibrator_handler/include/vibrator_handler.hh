#pragma once

#include "application_state.hh"
#include "hal/i_pwm.hh"
#include "messages.hh"
#include "pooled_thread_base.hh"
#include "post_office.hh"
#include "vibration.hh"
#include "vibration_handler_state_machine_base.hh"

#include <memory>
#include <optional>

struct VibratorHandlerData : VibrationHandlerStateMachineData
{
    struct Pattern
    {
        // Expired when the pattern has ended
        os::TimerHandle timer;
    };

    struct FindWatch : VibrationHandlerStateMachineData::FindWatch, Pattern
    {
    };

    struct TurnLeft : VibrationHandlerStateMachineData::TurnLeft, Pattern
    {
    };

    struct TurnRight : VibrationHandlerStateMachineData::TurnRight, Pattern
    {
    };

    struct DestinationReached : VibrationHandlerStateMachineData::DestinationReached, Pattern
    {
    };
};

/// Vibrates on incoming calls (until answered/ended), when the phone looks for the watch, on
/// navigation events (if enabled in the configuration), messages and when the charger is connected
class VibratorHandler : public PooledThreadBase,
                        public VibrationHandlerStateMachineBase<VibratorHandler, VibratorHandlerData>
{
public:
    // Incoming calls: On and off periodically, until answered/ended or the timeout
    static constexpr auto kCallOn = 250ms;
    static constexpr auto kCallOff = 1s;
    static constexpr auto kCallTimeout = 5100ms;

    // When the phone looks for the watch: three buzzes, i.e., for 5 seconds
    static constexpr auto kFindOn = 1s;
    static constexpr auto kFindOff = 1s;

    static constexpr auto kMessageOn = 250ms;
    static constexpr auto kChargingOn = 100ms;

    // Navigation patterns: short and long buzzes, with a gap between them
    static constexpr auto kNavigationShortOn = 150ms;
    static constexpr auto kNavigationLongOn = 500ms;
    static constexpr auto kNavigationGap = 200ms;

    VibratorHandler(hal::IPwm& motor,
                    ApplicationState& application_state,
                    PostOffice<MSG::AllMessages>& post_office);

private:
    friend VibrationHandlerStateMachineBase;

    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    // Start the near or at variant of the pattern, for the pending navigation event
    void StartPattern(VibratorHandlerData::Pattern& state,
                      std::span<const Vibration::Buzz> near,
                      std::span<const Vibration::Buzz> at);

    // State machine implementation
    void Enter(IncomingCall&);
    void Enter(FindWatch&);
    void Enter(Message&);
    void Enter(Charging&);
    void Enter(TurnLeft&);
    void Enter(TurnRight&);
    void Enter(DestinationReached&);

    Idle::Next Evaluate(Idle&);
    IncomingCall::Next Evaluate(IncomingCall&);
    FindWatch::Next Evaluate(FindWatch&);
    Message::Next Evaluate(Message&);
    Charging::Next Evaluate(Charging&);
    TurnLeft::Next Evaluate(TurnLeft&);
    TurnRight::Next Evaluate(TurnRight&);
    DestinationReached::Next Evaluate(DestinationReached&);

    void Exit(IncomingCall&);
    void Exit(FindWatch&);

    ApplicationState& m_state;

    std::unique_ptr<Mailbox<MSG::AllMessages>> m_mailbox;
    ListenerCookie m_state_listener;

    ApplicationState::PartialReadOnlyCache<AS::battery::charging> m_state_cache;

    Vibration m_vibration;

    // kNear or kAt, the latest one
    std::optional<MSG::NavigationEvent> m_pending_navigation;
    bool m_pending_message {false};
    bool m_incoming_call {false};
    bool m_find_watch {false};
};
