#pragma once

#include "application_state.hh"
#include "messages.hh"
#include "navigation_state_machine_base.hh"
#include "pooled_thread_base.hh"
#include "post_office.hh"

struct NavigationHandlerData : NavigationStateMachineData
{
    // The turn being approached, to detect a new turn
    struct Turn
    {
        // The closest distance seen
        uint32_t closest {0};
        TurnSymbol symbol {TurnSymbol::kNone};
    };

    struct Near : NavigationStateMachineData::Near, Turn
    {
    };

    struct At : NavigationStateMachineData::At, Turn
    {
    };
};

/**
 * @brief Sends MSG::navigation_event when approaching turns from Gadgetbridge
 *
 * Each turn gives kNear and kAt at most once, and kFar when a new turn starts.
 */
class NavigationHandler
    : public PooledThreadBase,
      public NavigationStateMachineBase<NavigationHandler, NavigationHandlerData>
{
public:
    static constexpr uint32_t kNearDistance = 50;
    static constexpr uint32_t kAtDistance = 15;

    // A distance increase beyond this (from the closest seen) is a new turn
    static constexpr uint32_t kNewTurnDistance = 20;

    NavigationHandler(ApplicationState& application_state,
                      PostOffice<MSG::AllMessages>& post_office);

private:
    friend NavigationStateMachineBase;

    std::optional<milliseconds> OnActivation() final;

    bool IsActive() const;
    bool IsNewTurn(const NavigationHandlerData::Turn& turn) const;
    void StartTurn(NavigationHandlerData::Turn& turn);
    void Send(MSG::NavigationEvent event);

    // State machine implementation
    NavigationOff::Next Evaluate(NavigationOff&);

    void Enter(Far&);
    Far::Next Evaluate(Far&);

    void Enter(Near&);
    Near::Next Evaluate(Near&);

    void Enter(At&);
    At::Next Evaluate(At&);

    ApplicationState& m_state;
    PostOffice<MSG::AllMessages>& m_post_office;

    ListenerCookie m_state_listener;
};
