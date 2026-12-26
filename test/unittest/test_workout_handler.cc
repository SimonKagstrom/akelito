#include "job_pool_thread.hh"
#include "position_offset.hh"
#include "test.hh"
#include "thread_fixture.hh"
#include "workout_handler.hh"

#include <vector>

namespace
{

constexpr auto kKnotsPerMeterPerSecond = 1.943844f;
constexpr GpsPosition kStart {.latitude = 59.34f, .longitude = 18.04f};
// About 111 m per 0.001 degrees
constexpr auto kDegreesPerMeter = 1.0f / 111195;

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        job_pool.AttachPooledThread(std::make_unique<WorkoutHandler>(state));
        SetThread(&job_pool);
        job_pool.Start("job_pool");
        RunLoopWhileReady();
        MoveTo(0, 0);
    }

    void SetWorkout(WorkoutControl workout)
    {
        state.Set<AS::workout::control>(workout);
        RunLoopWhileReady();
    }

    void SetFix(bool fix)
    {
        state.Set<AS::gps::status>(fix ? GpsStatus::kPositionValid : GpsStatus::kNoFix);
        RunLoopWhileReady();
    }

    // A new sample from the GPS, with the position in meters north of the start
    void MoveTo(float meters_north, float speed)
    {
        north = meters_north;
        auto qw = state.CheckoutQueuedWriter<AS::gps::utc, AS::position>();
        qw.Set<AS::position>(
            GpsData {.position = {kStart.latitude + north * kDegreesPerMeter, kStart.longitude},
                     .speed = speed * kKnotsPerMeterPerSecond,
                     .heading = 0});
        qw.Set<AS::gps::utc>(++utc);
    }

    // With a sample each second
    void Run(seconds time, float speed)
    {
        for (auto t = 0s; t < time; t += 1s)
        {
            AdvanceTimeAndRunLoop(999ms);
            MoveTo(north + speed, speed);
            AdvanceTimeAndRunLoop(1ms);
        }
        // The timer might be before the last sample
        AdvanceTimeAndRunLoop(0ms);
    }

    uint32_t Distance()
    {
        return state.Get<AS::workout::distance>();
    }

    uint32_t Time()
    {
        return state.Get<AS::workout::time>();
    }

    // As the accelerometer handler
    void AddSteps(uint32_t steps)
    {
        state.Set<AS::steps>(state.Get<AS::steps>() + steps);
    }

    uint32_t Steps()
    {
        return state.Get<AS::workout::steps>();
    }

    uint32_t Pace()
    {
        return state.Get<AS::workout::pace>();
    }

    uint32_t CurrentPace()
    {
        return state.Get<AS::workout::current_pace>();
    }

    // The rows of the track, i.e., the length since it goes north. North is up
    std::vector<int> TrackRows()
    {
        const auto track = state.LockReadable<AS::workout::track>();
        std::vector<int> out;

        for (auto y = 0; y < TrackBitmap::kHeight; y++)
        {
            for (auto x = 0; x < TrackBitmap::kWidth; x++)
            {
                if (track->IsSet(x, y))
                {
                    out.push_back(y);
                    break;
                }
            }
        }

        return out;
    }

    ApplicationState state;
    JobPoolThread job_pool;
    float north {0};
    uint32_t utc {1000};
};

// The last sample can be published a second later
doctest::Approx
About(double value, double margin = 4)
{
    return doctest::Approx(value).epsilon(margin / value);
}

} // namespace

TEST_SUITE_BEGIN("workout_handler");

TEST_CASE("the pace is in seconds per km")
{
    CHECK(WorkoutHandler::ToPace(1000, 5min) == 300);
    CHECK(WorkoutHandler::ToPace(3, 1s) == 333);
    CHECK(WorkoutHandler::ToPace(42195, 3h) == 256);
    // Rounded
    CHECK(WorkoutHandler::ToPace(1000, 300600ms) == 301);

    // Unknown when too slow, or without any distance or time
    CHECK(WorkoutHandler::ToPace(1000, 3599s) == 3599);
    CHECK(WorkoutHandler::ToPace(1000, 1h) == 0);
    CHECK(WorkoutHandler::ToPace(0, 10s) == 0);
    CHECK(WorkoutHandler::ToPace(0, 0s) == 0);
}

TEST_CASE("the distance without a fix is estimated from the speed")
{
    // Within the limits
    CHECK(WorkoutHandler::EstimateDistance(100, 3, 40s) == doctest::Approx(120));
    CHECK(WorkoutHandler::EstimateDistance(100, 3, 40500ms) == doctest::Approx(121.5));

    // Not shorter than the straight line
    CHECK(WorkoutHandler::EstimateDistance(100, 3, 20s) == doctest::Approx(100));
    CHECK(WorkoutHandler::EstimateDistance(100, 0, 40s) == doctest::Approx(100));

    // E.g., after standing still meanwhile
    CHECK(WorkoutHandler::EstimateDistance(100, 3, 10min) == doctest::Approx(150));
    CHECK(WorkoutHandler::EstimateDistance(0, 3, 10min) == 0);
}

TEST_CASE_FIXTURE(Fixture, "nothing is measured without a workout")
{
    SetFix(true);
    Run(10s, 3);

    CHECK(Distance() == 0);
    CHECK(Time() == 0);
    CHECK(Pace() == 0);
    CHECK(CurrentPace() == 0);
}

TEST_CASE_FIXTURE(Fixture, "the distance, time and pace are measured")
{
    SetFix(true);
    SetWorkout(WorkoutControl::kRunning);
    Run(100s, 4);

    CHECK(Time() == 100);
    CHECK(Distance() == About(400));
    CHECK(Pace() == About(250));
    CHECK(CurrentPace() == 250);

    WHEN("the speed changes")
    {
        Run(5s, 2);

        THEN("the current pace follows, slowly")
        {
            CHECK(CurrentPace() > 270);
            CHECK(CurrentPace() < 450);
            CHECK(Pace() == About(256));

            Run(60s, 2);
            CHECK(CurrentPace() == About(500));
            CHECK(Pace() < 330);
        }
    }

    WHEN("standing still, with a noisy speed")
    {
        const auto distance = Distance();
        Run(120s, 0.4f);

        THEN("the distance stands still, but not the time")
        {
            CHECK(Distance() <= distance + 4);
            CHECK(Time() == 220);
            CHECK(Pace() == About(550, 8));
            CHECK(CurrentPace() == 0);
        }
    }

    WHEN("only the position is updated, without a new speed")
    {
        const auto distance = Distance();
        for (auto i = 0; i < 10; i++)
        {
            state.Set<AS::position>(GpsData {.position = kStart, .speed = 100, .heading = 0});
            RunLoopWhileReady();
        }

        THEN("it isn't counted")
        {
            AdvanceTimeAndRunLoop(1s);
            CHECK(Distance() <= distance + 4);
        }
    }

    WHEN("a new workout is started after it's stopped")
    {
        SetWorkout(WorkoutControl::kOff);
        Run(10s, 4);
        // Kept until then
        CHECK(Time() == 100);
        SetWorkout(WorkoutControl::kRunning);

        THEN("it starts from zero")
        {
            CHECK(Distance() == 0);
            CHECK(Time() == 0);
            CHECK(Pace() == 0);
            CHECK(CurrentPace() == 0);

            Run(10s, 4);
            CHECK(Time() == 10);
            CHECK(Distance() == About(40));
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a workout can be paused")
{
    SetFix(true);
    SetWorkout(WorkoutControl::kRunning);
    Run(10s, 4);
    AdvanceTimeAndRunLoop(500ms);

    SetWorkout(WorkoutControl::kPaused);
    const auto distance = Distance();
    CHECK(distance == 40);
    CHECK(Time() == 10);
    CHECK(CurrentPace() == 0);

    Run(100s, 4);
    CHECK(Distance() == distance);
    CHECK(Time() == 10);

    WHEN("it's resumed")
    {
        SetWorkout(WorkoutControl::kRunning);

        THEN("it continues, with the part of a second before the pause")
        {
            AdvanceTimeAndRunLoop(499ms);
            CHECK(Time() == 10);
            AdvanceTimeAndRunLoop(1ms);
            CHECK(Time() == 11);

            Run(10s, 4);
            CHECK(Time() == 21);
            // What was moved during the pause isn't counted
            CHECK(Distance() == About(80, 6));
        }
    }

    WHEN("it's resumed without a fix")
    {
        SetFix(false);
        SetWorkout(WorkoutControl::kRunning);
        AdvanceTimeAndRunLoop(10s);
        CHECK(Time() == 20);
        MoveTo(2000, 4);
        SetFix(true);

        THEN("it's measured from the first position")
        {
            Run(10s, 4);
            CHECK(Distance() == About(80, 6));
        }

        AND_WHEN("it's paused again before the fix")
        {
            SetFix(false);
            SetWorkout(WorkoutControl::kPaused);
            SetWorkout(WorkoutControl::kRunning);
            SetWorkout(WorkoutControl::kPaused);
            AdvanceTimeAndRunLoop(10s);

            THEN("the time stops")
            {
                CHECK(Time() == 20);
            }
        }
    }

    WHEN("it's stopped")
    {
        SetWorkout(WorkoutControl::kOff);
        Run(10s, 4);

        THEN("the values are kept")
        {
            CHECK(Distance() == distance);
            CHECK(Time() == 10);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the steps of a workout are counted")
{
    AddSteps(1000);
    SetWorkout(WorkoutControl::kRunning);
    CHECK(Steps() == 0);

    // Also without a fix
    AddSteps(17);
    AdvanceTimeAndRunLoop(1s);
    CHECK(Steps() == 17);
    SetFix(true);
    AddSteps(20);
    AdvanceTimeAndRunLoop(1s);
    CHECK(Steps() == 37);

    WHEN("it's paused")
    {
        AddSteps(3);
        SetWorkout(WorkoutControl::kPaused);

        THEN("the steps until then are included")
        {
            CHECK(Steps() == 40);
        }

        AND_WHEN("walking during the pause")
        {
            AddSteps(100);
            AdvanceTimeAndRunLoop(10s);
            CHECK(Steps() == 40);
            SetWorkout(WorkoutControl::kRunning);
            AddSteps(5);
            AdvanceTimeAndRunLoop(1s);

            THEN("those steps aren't included")
            {
                CHECK(Steps() == 45);
            }
        }
    }

    WHEN("it's stopped")
    {
        SetWorkout(WorkoutControl::kOff);
        AddSteps(100);
        AdvanceTimeAndRunLoop(10s);

        THEN("the steps are kept, until the next workout")
        {
            CHECK(Steps() == 37);

            SetWorkout(WorkoutControl::kRunning);
            CHECK(Steps() == 0);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the fix is lost during a workout")
{
    SetFix(true);
    SetWorkout(WorkoutControl::kRunning);
    Run(10s, 4);
    SetFix(false);
    AdvanceTimeAndRunLoop(50s);

    CHECK(Distance() == 40);
    CHECK(Time() == 60);
    CHECK(CurrentPace() == 0);

    WHEN("it's back, after some turns")
    {
        MoveTo(north + 160, 4);
        SetFix(true);
        AdvanceTimeAndRunLoop(1s);

        THEN("the distance at the earlier speed is added")
        {
            CHECK(Distance() == About(240, 2));
            Run(10s, 4);
            CHECK(Distance() == About(280, 6));
        }
    }

    WHEN("it's back further away than the earlier speed gives")
    {
        MoveTo(north + 300, 4);
        SetFix(true);
        AdvanceTimeAndRunLoop(1s);

        THEN("the straight line is added")
        {
            CHECK(Distance() == About(340, 2));
        }
    }

    WHEN("the workout is paused before it's back")
    {
        SetWorkout(WorkoutControl::kPaused);
        MoveTo(north + 200, 4);
        SetFix(true);
        SetWorkout(WorkoutControl::kRunning);
        AdvanceTimeAndRunLoop(1s);

        THEN("the line isn't added")
        {
            CHECK(Distance() == 40);
        }
    }

    WHEN("the workout is stopped before it's back")
    {
        SetWorkout(WorkoutControl::kOff);
        AdvanceTimeAndRunLoop(10s);

        THEN("the time stops")
        {
            CHECK(Time() == 60);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the track of a workout is drawn")
{
    SetFix(true);
    Run(5s, 4);
    CHECK(TrackRows().empty());

    SetWorkout(WorkoutControl::kRunning);
    Run(10s, 4);

    // 40 m, with 2 m per pixel
    const auto rows = TrackRows();
    CHECK(rows.size() == doctest::Approx(21).epsilon(0.05));
    CHECK(rows.back() - rows.front() + 1 == rows.size());
    CHECK(rows.back() == doctest::Approx(TrackBitmap::kHeight / 2).epsilon(0.05));
    CHECK(state.LockReadable<AS::workout::track>()->Current()->y == rows.front());

    WHEN("standing still, with a drifting position")
    {
        const auto generation = state.Get<AS::workout::track_generation>();
        MoveTo(north + 10, 0.4f);
        AdvanceTimeAndRunLoop(1s);

        THEN("the drift isn't drawn")
        {
            CHECK(state.Get<AS::workout::track_generation>() == generation);
        }
    }

    WHEN("moving on")
    {
        const auto generation = state.Get<AS::workout::track_generation>();
        MoveTo(north + 10, 4);
        AdvanceTimeAndRunLoop(1s);

        THEN("the generation is published")
        {
            CHECK(state.Get<AS::workout::track_generation>() != generation);
        }
    }

    WHEN("the fix is lost for a while")
    {
        SetFix(false);
        AdvanceTimeAndRunLoop(5s);
        MoveTo(north + 16, 4);
        CHECK(TrackRows() == rows);
        SetFix(true);

        THEN("a straight line is drawn")
        {
            const auto all = TrackRows();

            CHECK(all.size() == doctest::Approx(29).epsilon(0.05));
            CHECK(all.back() - all.front() + 1 == all.size());
        }
    }

    WHEN("it's paused while moving")
    {
        SetWorkout(WorkoutControl::kPaused);
        Run(5s, 4);
        CHECK(TrackRows() == rows);
        SetWorkout(WorkoutControl::kRunning);

        THEN("there's a gap in the track")
        {
            const auto all = TrackRows();

            CHECK(all.size() == rows.size() + 1);
            CHECK(all.back() - all.front() + 1 == doctest::Approx(31).epsilon(0.05));
        }
    }

    WHEN("it's stopped")
    {
        SetWorkout(WorkoutControl::kOff);
        Run(5s, 4);

        THEN("the track is kept, until the next workout")
        {
            CHECK(TrackRows() == rows);

            SetWorkout(WorkoutControl::kRunning);
            CHECK(TrackRows() == std::vector {TrackBitmap::kHeight / 2});
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a workout without a fix only has a time")
{
    SetWorkout(WorkoutControl::kRunning);
    AdvanceTimeAndRunLoop(10s);

    CHECK(Time() == 10);
    CHECK(Distance() == 0);
    CHECK(Pace() == 0);

    SetWorkout(WorkoutControl::kOff);
    AdvanceTimeAndRunLoop(10s);
    CHECK(Time() == 10);
}

TEST_SUITE_END();
