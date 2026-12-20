#include "navigation_handler.hh"

#include <algorithm>

NavigationHandler::NavigationHandler(ApplicationState& application_state,
                                     PostOffice<MSG::AllMessages>& post_office)
    : m_state(application_state)
    , m_post_office(post_office)
    , m_state_listener(m_state.AttachListener<AS::navigation::active,
                                              AS::navigation::turn_symbol,
                                              AS::navigation::distance_to_next>(GetNotifier()))
{
}

std::optional<milliseconds>
NavigationHandler::OnActivation()
{
    RunStateMachine();

    return std::nullopt;
}

bool
NavigationHandler::IsActive() const
{
    return m_state.Get<AS::navigation::active>();
}

bool
NavigationHandler::IsNewTurn(const NavigationHandlerData::Turn& turn) const
{
    return m_state.Get<AS::navigation::turn_symbol>() != turn.symbol ||
           m_state.Get<AS::navigation::distance_to_next>() > turn.closest + kNewTurnDistance;
}

void
NavigationHandler::StartTurn(NavigationHandlerData::Turn& turn)
{
    turn.symbol = m_state.Get<AS::navigation::turn_symbol>();
    turn.closest = m_state.Get<AS::navigation::distance_to_next>();
}

void
NavigationHandler::Send(MSG::NavigationEvent event)
{
    m_post_office.Send<MSG::navigation_event>({event});
}


// State machine implementation
NavigationHandler::NavigationOff::Next
NavigationHandler::Evaluate(NavigationOff&)
{
    if (IsActive())
    {
        return State::kFar;
    }

    return kStay;
}


void
NavigationHandler::Enter(Far&)
{
    Send(MSG::NavigationEvent::kFar);
}

NavigationHandler::Far::Next
NavigationHandler::Evaluate(Far&)
{
    if (!IsActive())
    {
        return State::kNavigationOff;
    }

    if (m_state.Get<AS::navigation::turn_symbol>() == TurnSymbol::kNone)
    {
        return kStay;
    }

    auto distance = m_state.Get<AS::navigation::distance_to_next>();
    if (distance <= kAtDistance)
    {
        return State::kAt;
    }
    if (distance <= kNearDistance)
    {
        return State::kNear;
    }

    return kStay;
}


void
NavigationHandler::Enter(Near& near)
{
    StartTurn(near);
    Send(MSG::NavigationEvent::kNear);
}

NavigationHandler::Near::Next
NavigationHandler::Evaluate(Near& near)
{
    if (!IsActive())
    {
        return State::kNavigationOff;
    }
    if (IsNewTurn(near))
    {
        return State::kFar;
    }

    auto distance = m_state.Get<AS::navigation::distance_to_next>();
    near.closest = std::min(near.closest, distance);

    if (distance <= kAtDistance)
    {
        return State::kAt;
    }

    return kStay;
}


void
NavigationHandler::Enter(At& at)
{
    StartTurn(at);
    Send(MSG::NavigationEvent::kAt);
}

NavigationHandler::At::Next
NavigationHandler::Evaluate(At& at)
{
    if (!IsActive())
    {
        return State::kNavigationOff;
    }
    if (IsNewTurn(at))
    {
        return State::kFar;
    }

    at.closest = std::min(at.closest, m_state.Get<AS::navigation::distance_to_next>());

    return kStay;
}
