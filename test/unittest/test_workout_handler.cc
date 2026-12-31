#include "job_pool_thread.hh"
#include "position_offset.hh"
#include "recorded_run.hh"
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
constexpr auto kBlock = seconds(PositionAverager::BlockSeconds(WorkoutMode::kRunning));
// At 4 m/s, what the distance can lag behind for each part of a workout: the first sample isn't
// used, and the first average is in the middle of its block. The last one can be the middle of the
// block before the one at the end
constexpr auto kLag = 4.0f * 2 * kBlock.count();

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
        auto qw = state.CheckoutQueuedWriter<AS::gps::utc, AS::gps::position>();
        qw.Set<AS::gps::position>(
            GpsData {.position = {kStart.latitude + north * kDegreesPerMeter, kStart.longitude},
                     .speed = speed * kKnotsPerMeterPerSecond,
                     .heading = 0});
        qw.Set<AS::gps::utc>(++utc);
    }

    // With a sample each second, moving the speed (in m/s) or step meters north each second
    void Run(seconds time, float speed, std::optional<float> step = std::nullopt)
    {
        for (auto t = 0s; t < time; t += 1s)
        {
            AdvanceTimeAndRunLoop(999ms);
            MoveTo(north + step.value_or(speed), speed);
            AdvanceTimeAndRunLoop(1ms);
        }
        // The timer might be before the last sample
        AdvanceTimeAndRunLoop(0ms);
    }

    // Without a fix, the GPS time still goes on
    void SkipSamples(seconds time)
    {
        utc += time.count();
    }

    // The samples of a recorded run, from start_utc
    void Replay(const std::vector<recorded_run::Sample>& samples, uint32_t start_utc)
    {
        for (auto i = 0u; i < samples.size(); i++)
        {
            const auto since_last = i == 0 ? 1 : samples[i].second - samples[i - 1].second;
            AdvanceTimeAndRunLoop(since_last * 1000ms - 1ms);
            {
                auto qw = state.CheckoutQueuedWriter<AS::gps::utc, AS::gps::position>();
                qw.Set<AS::gps::position>(recorded_run::ToGpsData(samples, i));
                utc = start_utc + samples[i].second;
                qw.Set<AS::gps::utc>(utc);
            }
            AdvanceTimeAndRunLoop(1ms);
        }
    }

    // Within kLag per part of the workout, and never longer than the real distance
    void CheckDistance(float meters, int parts = 1)
    {
        CHECK(Distance() <= meters);
        CHECK(Distance() + parts * kLag >= meters);
    }

    // The average pace, from a distance as CheckDistance()
    void CheckPace(float meters, seconds time)
    {
        CHECK(Pace() >= WorkoutHandler::ToPace(meters, time));
        CHECK(Pace() <= WorkoutHandler::ToPace(meters - kLag, time));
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
    CheckDistance(400);
    CheckPace(400, 100s);
    CHECK(CurrentPace() == 250);

    WHEN("the speed changes")
    {
        Run(5s, 2);

        THEN("the current pace follows, slowly")
        {
            CHECK(CurrentPace() > 270);
            CHECK(CurrentPace() < 450);
            CheckPace(410, 105s);

            Run(60s, 2);
            CHECK(CurrentPace() == About(500));
            CheckPace(530, 165s);
        }
    }

    WHEN("standing still, with a noisy speed and a drifting position")
    {
        const auto distance = Distance();
        Run(120s, 0.4f, 2);

        THEN("the distance stands still, apart from the lag, but not the time")
        {
            CHECK(Distance() <= distance + kLag);
            CHECK(Time() == 220);
            CheckPace(400, 220s);
            CHECK(CurrentPace() == 0);
        }
    }

    WHEN("only the position is updated, without a new speed")
    {
        const auto distance = Distance();
        for (auto i = 0; i < 10; i++)
        {
            state.Set<AS::gps::position>(GpsData {.position = kStart, .speed = 100, .heading = 0});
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

            Run(30s, 4);
            CHECK(Time() == 30);
            CheckDistance(120);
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
    CheckDistance(40);
    CHECK(distance > 0);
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
            CheckDistance(80, 2);
            CHECK(Distance() > distance);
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
            CheckDistance(80, 2);
            CHECK(Distance() > distance);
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
    const auto distance = Distance();
    SetFix(false);
    AdvanceTimeAndRunLoop(50s);
    SkipSamples(50s);

    CHECK(Distance() == distance);
    CHECK(Time() == 60);
    CHECK(CurrentPace() == 0);

    WHEN("it's back, further on")
    {
        MoveTo(north + 200, 4);
        SetFix(true);
        Run(10s, 4);

        THEN("the straight line is added, as in the recorded track")
        {
            CHECK(Distance() >= distance + 200);
            CheckDistance(280);
        }
    }

    WHEN("the workout is paused before it's back")
    {
        SetWorkout(WorkoutControl::kPaused);
        const auto paused = Distance();
        MoveTo(north + 200, 4);
        SetFix(true);
        SetWorkout(WorkoutControl::kRunning);
        Run(10s, 4);

        THEN("the line isn't added")
        {
            CHECK(Distance() <= paused + 40);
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

    // Slowly, since the picture is only 64 m north of the start at 2 m per pixel
    SetWorkout(WorkoutControl::kRunning);
    Run(20s, 2);

    // From the first average. The same as the distance, since it goes north
    const auto rows = TrackRows();
    REQUIRE(!rows.empty());
    CHECK(rows.size() == doctest::Approx(Distance() / 2 + 1).epsilon(0.05));
    CHECK(rows.back() - rows.front() + 1 == rows.size());
    CHECK(rows.back() == doctest::Approx(TrackBitmap::kHeight / 2).epsilon(0.05));
    CHECK(state.LockReadable<AS::workout::track>()->Current()->y == rows.front());

    WHEN("standing still, with a drifting position")
    {
        // The rest of the moving block
        Run(kBlock, 0.4f);
        const auto generation = state.Get<AS::workout::track_generation>();
        Run(20s, 0.4f, 3);

        THEN("the drift isn't drawn")
        {
            CHECK(state.Get<AS::workout::track_generation>() == generation);
        }
    }

    WHEN("moving on")
    {
        const auto generation = state.Get<AS::workout::track_generation>();
        Run(kBlock, 2);

        THEN("the generation is published")
        {
            CHECK(state.Get<AS::workout::track_generation>() != generation);
        }
    }

    WHEN("the fix is lost for a while")
    {
        SetFix(false);
        AdvanceTimeAndRunLoop(10s);
        SkipSamples(10s);
        MoveTo(north + 10, 2);
        SetFix(true);
        CHECK(TrackRows() == rows);
        Run(kBlock, 2);

        THEN("a straight line is drawn")
        {
            const auto all = TrackRows();

            CHECK(all.size() == doctest::Approx(Distance() / 2 + 1).epsilon(0.05));
            CHECK(all.back() - all.front() + 1 == all.size());
        }
    }

    WHEN("it's paused while moving")
    {
        SetWorkout(WorkoutControl::kPaused);
        const auto paused = TrackRows();
        Run(5s, 2);
        CHECK(TrackRows() == paused);
        SetWorkout(WorkoutControl::kRunning);
        Run(kBlock, 2);

        THEN("there's a gap in the track, before the first new average")
        {
            const auto all = TrackRows();

            CHECK(all.size() == paused.size() + 1);
            CHECK(all.back() - all.front() + 1 > all.size());
        }
    }

    WHEN("it's stopped")
    {
        SetWorkout(WorkoutControl::kOff);
        const auto stopped = TrackRows();
        Run(5s, 4);

        THEN("the track is kept, until the next workout")
        {
            CHECK(TrackRows() == stopped);

            SetWorkout(WorkoutControl::kRunning);
            CHECK(TrackRows().empty());
            Run(kBlock, 4);
            CHECK(TrackRows() == std::vector {TrackBitmap::kHeight / 2});
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a recorded run is measured as its averaged positions")
{
    // At the start of a block, after the last sample
    constexpr uint32_t kStartUtc = 1005;
    const auto samples = recorded_run::Samples();
    auto mode = WorkoutMode::kRunning;
    SUBCASE("running")
    {
    }
    SUBCASE("cycling")
    {
        mode = WorkoutMode::kCycling;
    }
    SUBCASE("raw")
    {
        mode = WorkoutMode::kRaw;
    }
    state.Set<AS::workout::mode>(mode);

    const auto averages = recorded_run::Averages(samples, kStartUtc, mode);
    const auto expected = recorded_run::Length(averages, [](const auto& a) { return a.position; });

    SetFix(true);
    SetWorkout(WorkoutControl::kRunning);
    Replay(samples, kStartUtc);
    SetWorkout(WorkoutControl::kOff);

    // As the recorded track
    CHECK(Distance() == doctest::Approx(expected).epsilon(0.001));
    if (mode == WorkoutMode::kRunning)
    {
        // Measured on a map
        CHECK(Distance() == doctest::Approx(recorded_run::kMeasuredDistance).epsilon(0.02));
    }
    CHECK(Time() == samples.back().second + 1);
}

TEST_CASE_FIXTURE(Fixture, "the mode is kept for the whole workout")
{
    SetFix(true);
    state.Set<AS::workout::mode>(WorkoutMode::kRaw);
    SetWorkout(WorkoutControl::kRunning);
    state.Set<AS::workout::mode>(WorkoutMode::kRunning);

    // Drifting while standing still, which only counts in the raw mode
    Run(20s, 0.1f, 2);
    CHECK(Distance() == About(38));

    WHEN("it's paused")
    {
        SetWorkout(WorkoutControl::kPaused);
        SetWorkout(WorkoutControl::kRunning);
        Run(20s, 0.1f, 2);

        THEN("it continues in the same mode")
        {
            CHECK(Distance() == About(76));
        }
    }

    WHEN("another one is started")
    {
        SetWorkout(WorkoutControl::kOff);
        SetWorkout(WorkoutControl::kRunning);
        Run(20s, 0.1f, 2);

        THEN("it has the new mode")
        {
            CHECK(Distance() == 0);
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
