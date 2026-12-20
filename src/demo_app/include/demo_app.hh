#pragma once

#include "application_state.hh"
#include "pooled_thread_base.hh"

#include <random>

/**
 * Simulates what the phone app would provide, while AS::demo_mode is active. The clock, which
 * advances a minute every second, the weather, which cycles through the conditions, and
 * navigation, which walks towards random turns.
 */
class DemoApp : public PooledThreadBase
{
public:
    // 2026-01-01 10:08 UTC, like in watch adverts
    static constexpr uint32_t kStartTime = 1767225600 + 10 * 3600 + 8 * 60;
    static constexpr auto kMinuteInterval = 1s;

    // Each turn is up to kMaxTurnDistance away, and approached by kNavigationStep each interval
    static constexpr uint32_t kMaxTurnDistance = 100;
    static constexpr uint32_t kNavigationStep = 10;
    static constexpr auto kNavigationInterval = 1s;
    // To see the regular UI before navigation starts
    static constexpr auto kNavigationStartDelay = 10s;

    /** Create before enabling demo mode, since only changes are acted on */
    explicit DemoApp(ApplicationState& state);

private:
    std::optional<milliseconds> OnActivation() final;

    void SetTime();

    // Step towards the turn, or to a new turn when passed
    void StepNavigation();

    ApplicationState& m_state;
    ListenerCookie m_state_listener;
    ApplicationState::PartialReadOnlyCache<AS::demo_mode> m_state_cache;
    os::TimerHandle m_minute_timer;
    os::TimerHandle m_navigation_timer;

    std::minstd_rand m_random;

    // Continues from where it was if demo mode is restarted
    uint32_t m_utc {kStartTime};

    // Until the next turn. Zero gives a new turn at the next step
    uint32_t m_distance_to_turn {0};
};
