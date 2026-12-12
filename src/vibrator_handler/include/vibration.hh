#pragma once

#include "hal/i_pwm.hh"
#include "time.hh"
#include "timer_manager.hh"


class Vibration
{
public:
    Vibration(hal::IPwm& motor, os::TimerManager& timer_manager);

    void Stop();

    void VibrateFor(milliseconds duration);

    virtual void
    PeriodicVibration(milliseconds on_time, milliseconds off_time, milliseconds timeout);

private:

    hal::IPwm& m_motor;
    os::TimerManager& m_timer_manager;
    os::TimerHandle m_timer;
    milliseconds m_stop_at {0ms};
};
