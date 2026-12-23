#pragma once

#include "hal/i_pwm.hh"
#include "time.hh"
#include "timer_manager.hh"

#include <array>
#include <span>
#include <utility>

class Vibration
{
public:
    enum class Strength : uint8_t
    {
        kLow,
        kMedium,
        kHigh,
        kValueCount,
    };

    struct Buzz
    {
        milliseconds on_time;
        // Off, after on_time and before the next buzz. Ignored for the last one
        milliseconds delay_to_next;
        Strength strength;
    };

    /** The PWM duty cycle for a strength */
    static constexpr uint8_t DutyCycle(Strength strength)
    {
        constexpr auto kDutyCycles = std::array<uint8_t, 3> {50, 75, 100};
        static_assert(kDutyCycles.size() == std::to_underlying(Strength::kValueCount));

        return kDutyCycles[std::to_underlying(strength)];
    }

    Vibration(hal::IPwm& motor, os::TimerManager& timer_manager);

    void Stop();

    void VibrateFor(milliseconds duration);

    void PeriodicVibration(milliseconds on_time, milliseconds off_time, milliseconds timeout);

    /**
     * @brief Vibrate with a pattern, starting with the first buzz now
     *
     * @param buzzes the pattern, which must outlive the returned timer (e.g., a static array).
     * Asserts that it isn't empty
     *
     * @return the timer, which is expired when the last buzz has ended. Releasing it cancels
     * the rest of the pattern, but leaves the motor as it is, i.e., call Stop(). nullptr for
     * an empty pattern
     */
    [[nodiscard]] os::TimerHandle RunPattern(std::span<const Buzz> buzzes);

private:
    hal::IPwm& m_motor;
    os::TimerManager& m_timer_manager;
    os::TimerHandle m_timer;
    milliseconds m_stop_at {0ms};
};
