#include "vibration.hh"

#include "debug_assert.hh"

constexpr auto kStrength = Vibration::DutyCycle(Vibration::Strength::kHigh);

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

os::TimerHandle
Vibration::RunPattern(std::span<const Buzz> buzzes)
{
    debug_assert(!buzzes.empty());
    if (buzzes.empty())
    {
        return nullptr;
    }

    // Not mixed with a single or periodic vibration
    m_timer = nullptr;

    m_motor.SetDutyCycle(DutyCycle(buzzes.front().strength));

    return m_timer_manager.StartTimer(
        buzzes.front().on_time,
        [this, buzzes, index = size_t {0}, on = true]() mutable -> std::optional<milliseconds> {
            if (on)
            {
                m_motor.SetDutyCycle(0);
                on = false;

                if (index + 1 == buzzes.size())
                {
                    return std::nullopt;
                }
                return buzzes[index].delay_to_next;
            }

            index++;
            on = true;
            m_motor.SetDutyCycle(DutyCycle(buzzes[index].strength));

            return buzzes[index].on_time;
        });
}
