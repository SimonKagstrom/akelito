#include "job_pool_thread.hh"
#include "night_mode_handler.hh"
#include "test.hh"
#include "thread_fixture.hh"

namespace
{

// 2025-12-12 00:00 UTC
constexpr uint32_t kMidnight = 1765497600;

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

    // In local time, i.e., with the current timezone
    void SetTime(uint32_t hour, uint32_t minute = 0)
    {
        const auto local = kMidnight + hour * 60 * 60 + minute * 60;

        state.Set<AS::clock>(local - state.Get<AS::timezone>() * 60);
        RunLoopWhileReady();
    }

    void SetInMotion(bool in_motion)
    {
        state.Set<AS::in_motion>(in_motion);
        RunLoopWhileReady();
    }

    // Still from now on, and long enough to fall asleep at night time
    void StayStill()
    {
        SetInMotion(false);
        AdvanceTimeAndRunLoop(NightModeHandler::kStillTimeout);
    }

    bool InStandbyMode()
    {
        const auto standby_mode = state.Get<AS::standby_mode>();

        // Always together
        REQUIRE(state.Get<AS::bluetooth::enabled>() == !standby_mode);

        return standby_mode;
    }

    ApplicationState state;

    std::unique_ptr<NightModeHandler> handler_owner {
        std::make_unique<NightModeHandler>(state)};
    // Valid after handler_owner has been moved to the job pool
    NightModeHandler& handler {*handler_owner};

    JobPoolThread job_pool;
};

} // namespace

TEST_SUITE_BEGIN("night_mode_handler");

TEST_CASE_FIXTURE(Fixture, "it's awake at startup")
{
    CHECK_FALSE(InStandbyMode());
}

TEST_CASE_FIXTURE(Fixture, "night time is between 21:00 and 06:00")
{
    REQUIRE(state.Get<AS::clock>() == 0);
    CHECK_FALSE(handler.IsNightTime());

    SetTime(20, 59);
    CHECK_FALSE(handler.IsNightTime());

    SetTime(21);
    CHECK(handler.IsNightTime());

    SetTime(0);
    CHECK(handler.IsNightTime());

    SetTime(5);
    CHECK(handler.IsNightTime());

    SetTime(5, 59);
    CHECK(handler.IsNightTime());

    SetTime(6);
    CHECK_FALSE(handler.IsNightTime());

    SetTime(6, 1);
    CHECK_FALSE(handler.IsNightTime());
}

TEST_CASE_FIXTURE(Fixture, "it stays awake while the time is unknown")
{
    REQUIRE(state.Get<AS::clock>() == 0);

    StayStill();
    AdvanceTimeAndRunLoop(1h);

    CHECK_FALSE(InStandbyMode());
}

TEST_CASE_FIXTURE(Fixture, "it stays awake during the day")
{
    SetTime(12);

    StayStill();
    AdvanceTimeAndRunLoop(1h);

    CHECK_FALSE(InStandbyMode());
}

TEST_CASE_FIXTURE(Fixture, "standby mode is entered when still at night time")
{
    SetTime(22);
    SetInMotion(false);

    AdvanceTimeAndRunLoop(NightModeHandler::kStillTimeout - 1ms);
    CHECK_FALSE(InStandbyMode());

    AdvanceTimeAndRunLoop(1ms);
    CHECK(InStandbyMode());
}

TEST_CASE_FIXTURE(Fixture, "standby mode is not entered during an update")
{
    SetTime(22);
    state.Set<AS::ota::active>(true);
    StayStill();
    AdvanceTimeAndRunLoop(1h);
    CHECK_FALSE(InStandbyMode());

    WHEN("the update is stopped")
    {
        state.Set<AS::ota::active>(false);
        RunLoopWhileReady();

        THEN("standby mode is entered, since it's been still for long enough")
        {
            CHECK(InStandbyMode());
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "motion at night time restarts the wait")
{
    SetTime(22);
    SetInMotion(false);
    AdvanceTimeAndRunLoop(NightModeHandler::kStillTimeout - 1min);

    SetInMotion(true);
    SetInMotion(false);

    AdvanceTimeAndRunLoop(NightModeHandler::kStillTimeout - 1ms);
    CHECK_FALSE(InStandbyMode());

    AdvanceTimeAndRunLoop(1ms);
    CHECK(InStandbyMode());
}

TEST_CASE_FIXTURE(Fixture, "a watch which is already still falls asleep when night time starts")
{
    SetTime(20, 59);
    StayStill();
    REQUIRE_FALSE(InStandbyMode());

    SetTime(21);

    AdvanceTimeAndRunLoop(NightModeHandler::kStillTimeout - 1ms);
    CHECK_FALSE(InStandbyMode());

    AdvanceTimeAndRunLoop(1ms);
    CHECK(InStandbyMode());
}

TEST_CASE_FIXTURE(Fixture, "night time ends at 06:00")
{
    SetTime(5, 59);
    SetInMotion(false);
    AdvanceTimeAndRunLoop(NightModeHandler::kStillTimeout - 1min);

    WHEN("it's 06:00 before the watch falls asleep")
    {
        SetTime(6);
        AdvanceTimeAndRunLoop(1h);

        THEN("it stays awake")
        {
            CHECK_FALSE(InStandbyMode());
        }
    }

    WHEN("it's 06:00 while moving")
    {
        SetInMotion(true);
        SetTime(6);
        StayStill();

        THEN("it stays awake")
        {
            CHECK_FALSE(InStandbyMode());
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "standby mode is left on motion")
{
    SetTime(23);
    StayStill();
    REQUIRE(InStandbyMode());

    // The clock doesn't tick in standby mode
    AdvanceTimeAndRunLoop(4h);
    REQUIRE(InStandbyMode());

    WHEN("it moves")
    {
        SetInMotion(true);

        THEN("standby mode is left, and it waits for the clock to be updated")
        {
            CHECK_FALSE(InStandbyMode());
            CHECK(handler.CurrentState() == NightModeHandler::State::kWakingUp);
        }

        AND_WHEN("the clock is updated to night time")
        {
            SetTime(3);

            THEN("it's night, and moving")
            {
                CHECK(handler.CurrentState() == NightModeHandler::State::kNightMotion);
            }

            AND_WHEN("it's still again")
            {
                StayStill();

                THEN("standby mode is entered again")
                {
                    CHECK(InStandbyMode());
                }
            }
        }

        AND_WHEN("the clock is updated to day time")
        {
            SetTime(8);

            THEN("it's day, and not night from the old time")
            {
                CHECK(handler.CurrentState() == NightModeHandler::State::kDay);
            }

            AND_WHEN("it's still again")
            {
                StayStill();
                AdvanceTimeAndRunLoop(1h);

                THEN("it stays awake")
                {
                    CHECK_FALSE(InStandbyMode());
                }
            }
        }

        AND_WHEN("the clock isn't updated")
        {
            // E.g., in demo mode
            AdvanceTimeAndRunLoop(NightModeHandler::kWakingUpTimeout - 1ms);
            REQUIRE(handler.CurrentState() == NightModeHandler::State::kWakingUp);
            AdvanceTimeAndRunLoop(1ms);

            THEN("the old time is used after the timeout")
            {
                CHECK(handler.CurrentState() == NightModeHandler::State::kNightMotion);
                CHECK_FALSE(InStandbyMode());
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "night time is in local time")
{
    WHEN("it's night time in UTC, but day time locally")
    {
        state.Set<AS::timezone>(-3 * 60);
        // 23:00 UTC
        SetTime(20);
        StayStill();

        THEN("it stays awake")
        {
            CHECK_FALSE(InStandbyMode());
        }
    }

    WHEN("it's day time in UTC, but night time locally")
    {
        state.Set<AS::timezone>(2 * 60);
        // 20:00 UTC
        SetTime(22);
        StayStill();

        THEN("standby mode is entered")
        {
            CHECK(InStandbyMode());
        }
    }
}

TEST_SUITE_END();
