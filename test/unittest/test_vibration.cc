#include "hal/mock/mock_pwm.hh"
#include "mock_debug_assert.hh"
#include "mock_time.hh"
#include "test.hh"
#include "timer_manager.hh"
#include "vibration.hh"

#include <array>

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

TEST_CASE_FIXTURE(Fixture, "a pattern runs the buzzes with their strengths, and then expires")
{
    using Strength = Vibration::Strength;

    constexpr auto kMedium = Vibration::DutyCycle(Strength::kMedium);
    constexpr auto kHigh = Vibration::DutyCycle(Strength::kHigh);
    static constexpr auto kPattern = std::array {
        Vibration::Buzz {100ms, 200ms, Strength::kMedium},
        Vibration::Buzz {50ms, 1s, Strength::kHigh},
    };

    REQUIRE(kMedium < kHigh);

    os::TimerHandle timer;
    {
        REQUIRE_CALL(motor, SetDutyCycle(kMedium));
        timer = vibration.RunPattern(kPattern);
    }
    REQUIRE(timer);
    CHECK_FALSE(timer->IsExpired());

    Advance(99ms);
    {
        REQUIRE_CALL(motor, SetDutyCycle(0));
        Advance(1ms); // 100 ms
    }

    Advance(199ms);
    {
        REQUIRE_CALL(motor, SetDutyCycle(kHigh));
        Advance(1ms); // 300 ms
    }

    {
        REQUIRE_CALL(motor, SetDutyCycle(0));
        Advance(50ms); // 350 ms
    }

    // At the end of the last buzz, i.e., without its delay
    CHECK(timer->IsExpired());

    // Nothing more
    Advance(2s);
}

TEST_CASE_FIXTURE(Fixture, "an empty pattern asserts, and doesn't vibrate")
{
    MockAssertHandler asserts;
    REQUIRE_CALL(asserts, OnAssert(_, _, _));

    FORBID_CALL(motor, SetDutyCycle(_));
    auto timer = vibration.RunPattern({});

    CHECK_FALSE(timer);
}

TEST_CASE_FIXTURE(Fixture, "releasing the timer cancels the rest of the pattern")
{
    static constexpr auto kPattern = std::array {
        Vibration::Buzz {100ms, 100ms, Vibration::Strength::kHigh},
        Vibration::Buzz {100ms, 100ms, Vibration::Strength::kHigh},
    };

    os::TimerHandle timer;
    {
        REQUIRE_CALL(motor, SetDutyCycle(kOn));
        timer = vibration.RunPattern(kPattern);
    }

    {
        REQUIRE_CALL(motor, SetDutyCycle(0));
        timer = nullptr;
        vibration.Stop();
    }

    Advance(1s);
}

TEST_SUITE_END();
