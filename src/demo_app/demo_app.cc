#include "demo_app.hh"

DemoApp::DemoApp(ApplicationState& state)
    : m_state(state)
    , m_state_listener(m_state.AttachListener<AS::demo_mode>(*this))
    , m_state_cache(m_state)
{
}

std::optional<milliseconds>
DemoApp::OnActivation()
{
    m_state_cache.Pull().OnChangedValue<AS::demo_mode>([this](auto, auto active) {
        if (!active)
        {
            m_minute_timer = nullptr;
            return;
        }

        m_state.Set<AS::clock>(m_utc);
        m_minute_timer = StartTimer(kMinuteInterval, [this]() {
            m_utc += 60;
            m_state.Set<AS::clock>(m_utc);

            return kMinuteInterval;
        });
    });

    return std::nullopt;
}
