#include "hal/mock/mock_pwm.hh"
#include "mock_time.hh"
#include "test.hh"
#include "timer_manager.hh"
#include "vibration.hh"

namespace
{

constexpr uint8_t kOn = 100;

class Fixture : public TimeFixture
{
public:
    // Advance the time and run the expired timers
    void Advance(milliseconds time)
    {
        AdvanceTime(time);
        timer_manager.Expire();
    }

    MockPwm motor;
    os::TimerManager timer_manager {m_sem};
    // Last, so that the timer is released before the timer manager is destroyed
    Vibration vibration {motor, timer_manager};
};

} // namespace

TEST_SUITE_BEGIN("vibration");

TEST_CASE_FIXTURE(Fixture, "a single vibration stops after the duration")
{
    {
        REQUIRE_CALL(motor, SetDutyCycle(kOn));
        vibration.VibrateFor(150ms);
    }

    // Nothing happens before the duration has passed
    Advance(149ms);

    {
        REQUIRE_CALL(motor, SetDutyCycle(0));
        Advance(1ms);
    }

    // ...and nothing after it
    Advance(1s);
}

TEST_CASE_FIXTURE(Fixture, "a periodic vibration alternates on and off until the timeout")
{
    {
        REQUIRE_CALL(motor, SetDutyCycle(kOn));
        vibration.PeriodicVibration(100ms, 200ms, 500ms);
    }

    {
        REQUIRE_CALL(motor, SetDutyCycle(0));
        Advance(100ms); // 100 ms
    }

    Advance(199ms);
    {
        REQUIRE_CALL(motor, SetDutyCycle(kOn));
        Advance(1ms); // 300 ms
    }

    {
        REQUIRE_CALL(motor, SetDutyCycle(0));
        Advance(100ms); // 400 ms
    }

    // The timeout is checked at the end of the off period
    {
        REQUIRE_CALL(motor, SetDutyCycle(0));
        Advance(200ms); // 600 ms
    }

    Advance(1s);
}

TEST_CASE_FIXTURE(Fixture, "a periodic vibration can be stopped")
{
    {
        REQUIRE_CALL(motor, SetDutyCycle(kOn));
        vibration.PeriodicVibration(100ms, 100ms, 1s);
    }

    {
        REQUIRE_CALL(motor, SetDutyCycle(0));
        vibration.Stop();
    }

    Advance(2s);
}

TEST_CASE_FIXTURE(Fixture, "a single vibration replaces a periodic one")
{
    {
        REQUIRE_CALL(motor, SetDutyCycle(kOn)).TIMES(2);
        vibration.PeriodicVibration(100ms, 100ms, 1s);
        vibration.VibrateFor(250ms);
    }

    // The periodic vibration would have turned the motor off here
    Advance(200ms);

    {
        REQUIRE_CALL(motor, SetDutyCycle(0));
        Advance(50ms);
    }

    Advance(2s);
}

TEST_SUITE_END();
