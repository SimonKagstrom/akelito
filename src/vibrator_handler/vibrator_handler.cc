#include "vibrator_handler.hh"

#include <array>

namespace
{

using Buzz = Vibration::Buzz;
using Strength = Vibration::Strength;

constexpr auto kShort = VibratorHandler::kNavigationShortOn;
constexpr auto kLong = VibratorHandler::kNavigationLongOn;
constexpr auto kGap = VibratorHandler::kNavigationGap;

template <size_t N>
constexpr std::array<Buzz, N>
ShortBuzzes(Strength strength)
{
    std::array<Buzz, N> out {};

    for (auto& buzz : out)
    {
        buzz = {kShort, kGap, strength};
    }

    return out;
}

// Static, since the patterns are used while they run
constexpr auto kFindBuzz =
    Buzz {VibratorHandler::kFindOn, VibratorHandler::kFindOff, Strength::kHigh};
constexpr auto kFind = std::array {kFindBuzz, kFindBuzz, kFindBuzz};

// Medium when near, and high at the turn
constexpr auto kLeftNear = ShortBuzzes<2>(Strength::kMedium);
constexpr auto kLeftAt = ShortBuzzes<2>(Strength::kHigh);
constexpr auto kRightNear = ShortBuzzes<3>(Strength::kMedium);
constexpr auto kRightAt = ShortBuzzes<3>(Strength::kHigh);
constexpr auto kDestinationNear = std::array {
    Buzz {kLong, kGap, Strength::kMedium},
    Buzz {kShort, kGap, Strength::kMedium},
};
constexpr auto kDestinationAt = std::array {
    Buzz {kLong, kGap, Strength::kHigh},
    Buzz {kShort, kGap, Strength::kHigh},
};

enum class Cue : uint8_t
{
    kNone,
    kLeft,
    kRight,
    kDestination,
};

Cue
ToCue(TurnSymbol symbol)
{
    switch (symbol)
    {
    case TurnSymbol::kTurnLeft:
    case TurnSymbol::kTurnSharpLeft:
    case TurnSymbol::kTurnSlightLeft:
    case TurnSymbol::kUturnLeft:
    case TurnSymbol::kRampLeft:
    case TurnSymbol::kForkLeft:
    case TurnSymbol::kRoundaboutLeft:
        return Cue::kLeft;
    case TurnSymbol::kTurnRight:
    case TurnSymbol::kTurnSharpRight:
    case TurnSymbol::kTurnSlightRight:
    case TurnSymbol::kUturnRight:
    case TurnSymbol::kRampRight:
    case TurnSymbol::kForkRight:
    case TurnSymbol::kRoundaboutRight:
        return Cue::kRight;
    case TurnSymbol::kDestination:
        return Cue::kDestination;
    case TurnSymbol::kNone:
    case TurnSymbol::kStraight:
    case TurnSymbol::kRoundaboutStraight:
    case TurnSymbol::kMerge:
    case TurnSymbol::kValueCount:
        break;
    }

    return Cue::kNone;
}

} // namespace

VibratorHandler::VibratorHandler(hal::IPwm& motor,
                                 ApplicationState& application_state,
                                 PostOffice<MSG::AllMessages>& post_office)
    : m_state(application_state)
    , m_mailbox(post_office.Subscribe<MSG::incoming_call,
                                      MSG::call_ended,
                                      MSG::call_started,
                                      MSG::find_device,
                                      MSG::message,
                                      MSG::navigation_event>(GetNotifier()))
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
        .On<MSG::find_device>([this](auto msg) { m_find_watch = msg->active; })
        .On<MSG::message>([this]() { m_pending_message = true; })
        .On<MSG::navigation_event>([this](auto msg) {
            if (msg->event == MSG::NavigationEvent::kFar)
            {
                // A new turn, so a cue for the last one is stale
                m_pending_navigation = std::nullopt;
            }
            else if (!m_incoming_call && m_state.Get<AS::configuration::navigation_buzz>())
            {
                m_pending_navigation = msg->event;
            }
        });

    RunStateMachine();

    return std::nullopt;
}

void
VibratorHandler::StartPattern(VibratorHandlerData::Pattern& state,
                              std::span<const Vibration::Buzz> near,
                              std::span<const Vibration::Buzz> at)
{
    const auto event = m_pending_navigation.value_or(MSG::NavigationEvent::kNear);

    m_pending_navigation = std::nullopt;
    state.timer = m_vibration.RunPattern(event == MSG::NavigationEvent::kAt ? at : near);
}


// State machine implementation
VibratorHandler::Idle::Next
VibratorHandler::Evaluate(Idle&)
{
    if (m_incoming_call)
    {
        return State::kIncomingCall;
    }

    if (m_find_watch)
    {
        return State::kFindWatch;
    }

    if (m_pending_navigation)
    {
        switch (ToCue(m_state.Get<AS::navigation::turn_symbol>()))
        {
        case Cue::kLeft:
            return State::kTurnLeft;
        case Cue::kRight:
            return State::kTurnRight;
        case Cue::kDestination:
            return State::kDestinationReached;
        case Cue::kNone:
            // E.g., straight ahead
            m_pending_navigation = std::nullopt;
            break;
        }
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
    // Stale after the call
    m_pending_navigation = std::nullopt;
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
VibratorHandler::Enter(FindWatch& find_watch)
{
    find_watch.timer = m_vibration.RunPattern(kFind);
}

VibratorHandler::FindWatch::Next
VibratorHandler::Evaluate(FindWatch& find_watch)
{
    if (m_incoming_call)
    {
        return State::kIncomingCall;
    }

    if (!m_find_watch || find_watch.timer->IsExpired())
    {
        return State::kIdle;
    }

    return kStay;
}

void
VibratorHandler::Exit(FindWatch&)
{
    m_find_watch = false;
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


void
VibratorHandler::Enter(TurnLeft& turn_left)
{
    StartPattern(turn_left, kLeftNear, kLeftAt);
}

VibratorHandler::TurnLeft::Next
VibratorHandler::Evaluate(TurnLeft& turn_left)
{
    return turn_left.timer->IsExpired() ? TurnLeft::Next(State::kIdle) : kStay;
}


void
VibratorHandler::Enter(TurnRight& turn_right)
{
    StartPattern(turn_right, kRightNear, kRightAt);
}

VibratorHandler::TurnRight::Next
VibratorHandler::Evaluate(TurnRight& turn_right)
{
    return turn_right.timer->IsExpired() ? TurnRight::Next(State::kIdle) : kStay;
}


void
VibratorHandler::Enter(DestinationReached& destination)
{
    StartPattern(destination, kDestinationNear, kDestinationAt);
}

VibratorHandler::DestinationReached::Next
VibratorHandler::Evaluate(DestinationReached& destination)
{
    return destination.timer->IsExpired() ? DestinationReached::Next(State::kIdle) : kStay;
}
