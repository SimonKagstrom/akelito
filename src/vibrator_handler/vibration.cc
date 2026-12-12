#include "vibration.hh"

constexpr uint8_t kStrength = 100;

Vibration::Vibration(hal::IPwm& motor, os::TimerManager& timer_manager)
    : m_motor(motor)
    , m_timer_manager(timer_manager)
{
}

void
Vibration::Stop()
{
    m_motor.SetDutyCycle(0);
    m_timer = nullptr;
}

void
Vibration::VibrateFor(milliseconds duration)
{
    m_motor.SetDutyCycle(kStrength);
    m_timer = m_timer_manager.StartTimer(duration, [this]() {
        Stop();
        return std::nullopt;
    });
}

void
Vibration::PeriodicVibration(milliseconds on_time, milliseconds off_time, milliseconds timeout)
{
    auto stop_at = os::GetTimeStamp() + timeout;

    m_motor.SetDutyCycle(kStrength);
    m_timer = m_timer_manager.StartTimer(
        on_time,
        [this, on_time, off_time, stop_at, on = true]() mutable -> std::optional<milliseconds> {
            if (os::GetTimeStamp() >= stop_at)
            {
                Stop();
                return std::nullopt;
            }
            on = !on;
            m_motor.SetDutyCycle(on ? kStrength : 0);
            return on ? on_time : off_time;
        });
}
