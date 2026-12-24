#pragma once

#include "application_state.hh"
#include "messages.hh"
#include "pooled_thread_base.hh"
#include "post_office.hh"

#include <memory>
#include <random>

/**
 * Simulates what the phone app would provide, while AS::demo_mode is active. The clock, which
 * advances a minute every second, the weather, which cycles through the conditions, and
 * navigation (while started by MSG::demo_navigation), which walks towards random turns.
 *
 * Also the GPS, which gets a fix a while after it's enabled and then runs in a circle, and (until
 * there's a real workout handler) the values of a workout. AS::gps::utc isn't set, since the demo
 * sets the clock.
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

    static constexpr auto kGpsFixTime = 3s;
    static constexpr auto kGpsInterval = 1s;
    static constexpr auto kWorkoutInterval = 1s;
    static constexpr uint32_t kMetersPerSecond = 3;

    /** Create before enabling demo mode, since only changes are acted on */
    DemoApp(ApplicationState& state, PostOffice<MSG::AllMessages>& post_office);

private:
    std::optional<milliseconds> OnActivation() final;

    void SetTime();

    // Start or stop navigation, which runs while in demo mode and started
    void UpdateNavigation();

    // Step towards the turn, or to a new turn when passed
    void StepNavigation();

    void UpdateGps();
    void StepGps();

    // Start, pause or stop the workout values, by AS::workout::state
    void UpdateWorkout();
    void StepWorkout();

    ApplicationState& m_state;
    std::unique_ptr<Mailbox<MSG::AllMessages>> m_mailbox;
    ListenerCookie m_state_listener;
    ApplicationState::PartialReadOnlyCache<AS::demo_mode> m_state_cache;
    os::TimerHandle m_minute_timer;
    os::TimerHandle m_navigation_timer;
    os::TimerHandle m_gps_timer;
    os::TimerHandle m_workout_timer;

    std::minstd_rand m_random;

    // Continues from where it was if demo mode is restarted
    uint32_t m_utc {kStartTime};

    // Until the next turn. Zero gives a new turn at the next step
    uint32_t m_distance_to_turn {0};

    // Around the circle, in radians
    float m_gps_angle {0};

    bool m_demo_mode {false};
    // By MSG::demo_navigation
    bool m_navigation_started {false};
    bool m_gps_on {false};
    // Running or paused
    bool m_in_workout {false};
};
