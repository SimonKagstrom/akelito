#include "application_validator.hh"

ApplicationValidator::ApplicationValidator(ApplicationState& state,
                                           PostOffice<MSG::AllMessages>& post_office)
    : m_state(state)
    , m_post_office(post_office)
    , m_state_listener(m_state.AttachListener<AS::bluetooth::connected>(GetNotifier()))
    , m_timer(StartTimer(kValidAfter))
{
}

std::optional<milliseconds>
ApplicationValidator::OnActivation()
{
    m_ble_has_connected |= m_state.Get<AS::bluetooth::connected>();

    if (m_timer->IsExpired() && m_ble_has_connected)
    {
        // Mark valid once bluetooth is up, after a grace period. Then stop the thread
        m_post_office.Send<MSG::application_is_valid>();

        Stop();
    }

    return std::nullopt;
}
