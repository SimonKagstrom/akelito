#pragma once

#include "hal/i_pwm.hh"
#include "messages.hh"
#include "pooled_thread_base.hh"
#include "post_office.hh"

#include <memory>

/// Vibrates on incoming calls (until answered/ended) and messages
class VibratorHandler : public PooledThreadBase
{
public:
    VibratorHandler(hal::IPwm& motor, PostOffice<MSG::AllMessages>& post_office);

private:
    void OnStartup() final;
    std::optional<milliseconds> OnActivation() final;

    void Vibrate(milliseconds time);

    hal::IPwm& m_motor;
    std::unique_ptr<Mailbox<MSG::AllMessages>> m_mailbox;
    os::TimerHandle m_timer;
};
