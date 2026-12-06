#pragma once

#include "application_state.hh"
#include "pooled_thread_base.hh"

/**
 * Simulates what the phone app would provide, while AS::demo_mode is active. For now the clock,
 * which advances a minute every second, and the weather, which cycles through the conditions.
 */
class DemoApp : public PooledThreadBase
{
public:
    // 2026-01-01 10:08 UTC, like in watch adverts
    static constexpr uint32_t kStartTime = 1767225600 + 10 * 3600 + 8 * 60;
    static constexpr auto kMinuteInterval = 1s;

    /** Create before enabling demo mode, since only changes are acted on */
    explicit DemoApp(ApplicationState& state);

private:
    std::optional<milliseconds> OnActivation() final;

    void SetTime();

    ApplicationState& m_state;
    ListenerCookie m_state_listener;
    ApplicationState::PartialReadOnlyCache<AS::demo_mode> m_state_cache;
    os::TimerHandle m_minute_timer;

    // Continues from where it was if demo mode is restarted
    uint32_t m_utc {kStartTime};
};
