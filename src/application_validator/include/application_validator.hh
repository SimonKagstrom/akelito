#pragma once

#include "messages.hh"
#include "pooled_thread_base.hh"
#include "post_office.hh"

/**
 * @brief Decides when the application works, i.e., that a new one shouldn't be rolled back
 *
 * For now when it has run for a while. Removed from the job pool after that.
 */
class ApplicationValidator : public PooledThreadBase
{
public:
    static constexpr auto kValidAfter = 10s;

    explicit ApplicationValidator(PostOffice<MSG::AllMessages>& post_office);

private:
    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    PostOffice<MSG::AllMessages>& m_post_office;
    os::TimerHandle m_timer;
};
