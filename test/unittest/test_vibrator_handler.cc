#include "hal/mock/mock_pwm.hh"
#include "job_pool_thread.hh"
#include "test.hh"
#include "thread_fixture.hh"
#include "vibrator_handler.hh"

namespace
{

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        // Pooled, like on the target. The job pool owns it from here on
        job_pool.AttachPooledThread(std::move(handler_owner));
        SetThread(&job_pool);

        job_pool.Start("job_pool");
        RunLoopWhileReady();
    }

    template <typename M>
    void Send(M message = {})
    {
        post_office.Send<M>(std::move(message));
        RunLoopWhileReady();
    }

    void SetCharging(bool charging)
    {
        state.Set<AS::battery::charging>(charging);
        RunLoopWhileReady();
    }

    bool IsVibrating() const
    {
        return duty_cycle > 0;
    }

    uint8_t duty_cycle {0};
    // Number of times the motor has been turned on
    unsigned vibrations {0};

    MockPwm motor;
    std::unique_ptr<trompeloeil::expectation> motor_calls {
        NAMED_ALLOW_CALL(motor, SetDutyCycle(_)).LR_SIDE_EFFECT({
            if (_1 > 0 && duty_cycle == 0)
            {
                vibrations++;
            }
            duty_cycle = _1;
        })};

    ApplicationState state;
    PostOffice<MSG::AllMessages> post_office;

    std::unique_ptr<VibratorHandler> handler_owner {
        std::make_unique<VibratorHandler>(motor, state, post_office)};

    JobPoolThread job_pool;
};

} // namespace

TEST_SUITE_BEGIN("vibrator_handler");

TEST_CASE_FIXTURE(Fixture, "the motor is still at startup")
{
    AdvanceTimeAndRunLoop(5s);

    CHECK_FALSE(IsVibrating());
    CHECK(vibrations == 0);
}

TEST_CASE_FIXTURE(Fixture, "messages give a short vibration")
{
    Send<MSG::message>();
    CHECK(IsVibrating());

    AdvanceTimeAndRunLoop(VibratorHandler::kMessageOn - 1ms);
    CHECK(IsVibrating());

    AdvanceTimeAndRunLoop(1ms);
    CHECK_FALSE(IsVibrating());

    AND_WHEN("another message is received")
    {
        AdvanceTimeAndRunLoop(1s);
        Send<MSG::message>();

        THEN("it vibrates again")
        {
            CHECK(IsVibrating());
            CHECK(vibrations == 2);

            AdvanceTimeAndRunLoop(VibratorHandler::kMessageOn);
            CHECK_FALSE(IsVibrating());
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "incoming calls vibrate periodically")
{
    Send<MSG::incoming_call>();
    CHECK(IsVibrating());

    AdvanceTimeAndRunLoop(VibratorHandler::kCallOn);
    CHECK_FALSE(IsVibrating());

    AdvanceTimeAndRunLoop(VibratorHandler::kCallOff - 1ms);
    CHECK_FALSE(IsVibrating());

    AdvanceTimeAndRunLoop(1ms);
    CHECK(IsVibrating());
    CHECK(vibrations == 2);

    WHEN("the call is answered")
    {
        Send<MSG::call_started>();

        THEN("the vibration stops")
        {
            CHECK_FALSE(IsVibrating());

            AdvanceTimeAndRunLoop(2s);
            CHECK(vibrations == 2);
        }
    }

    WHEN("the call ends")
    {
        Send<MSG::call_ended>();

        THEN("the vibration stops")
        {
            CHECK_FALSE(IsVibrating());

            AdvanceTimeAndRunLoop(2s);
            CHECK(vibrations == 2);
        }
    }

    WHEN("the call isn't answered for a long time")
    {
        AdvanceTimeAndRunLoop(VibratorHandler::kCallTimeout);

        THEN("the vibration times out")
        {
            CHECK_FALSE(IsVibrating());
            auto count = vibrations;

            AdvanceTimeAndRunLoop(VibratorHandler::kCallTimeout);
            CHECK(vibrations == count);
        }

        AND_THEN("the next call vibrates again")
        {
            Send<MSG::call_ended>();
            Send<MSG::incoming_call>();

            CHECK(IsVibrating());
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a message during a call vibrates after the call")
{
    Send<MSG::incoming_call>();
    Send<MSG::message>();

    // Off phase of the call
    AdvanceTimeAndRunLoop(VibratorHandler::kCallOn);
    CHECK_FALSE(IsVibrating());

    Send<MSG::call_ended>();
    CHECK(IsVibrating());

    AdvanceTimeAndRunLoop(VibratorHandler::kMessageOn);
    CHECK_FALSE(IsVibrating());
}

TEST_CASE_FIXTURE(Fixture, "connecting the charger gives a very short vibration")
{
    SetCharging(true);
    CHECK(IsVibrating());

    AdvanceTimeAndRunLoop(VibratorHandler::kChargingOn);
    CHECK_FALSE(IsVibrating());

    AND_WHEN("it stays connected")
    {
        AdvanceTimeAndRunLoop(5s);

        THEN("there are no more vibrations")
        {
            CHECK(vibrations == 1);
        }
    }

    AND_WHEN("the charger is disconnected")
    {
        SetCharging(false);

        THEN("it doesn't vibrate")
        {
            CHECK_FALSE(IsVibrating());
            CHECK(vibrations == 1);
        }
    }
}

TEST_SUITE_END();
