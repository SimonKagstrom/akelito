#pragma once

#include "application_state.hh"
#include "messages.hh"
#include "pooled_thread_base.hh"
#include "post_office.hh"

/**
 * @brief Decides when the application works, i.e., that a new one shouldn't be rolled back
 *
 * It does when it has been connected over Bluetooth, after a grace period. Removed from the job pool
 * after that.
 */
class ApplicationValidator : public PooledThreadBase
{
public:
    static constexpr auto kValidAfter = 2min;

    explicit ApplicationValidator(ApplicationState& state,
                                  PostOffice<MSG::AllMessages>& post_office);

private:
    std::optional<milliseconds> OnActivation() final;

    ApplicationState& m_state;
    PostOffice<MSG::AllMessages>& m_post_office;
    ListenerCookie m_state_listener;
    os::TimerHandle m_timer;

    bool m_ble_has_connected {false};
};
