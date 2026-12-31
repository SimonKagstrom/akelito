#include "mock_filesystem.hh"
#include "recorded_run.hh"
#include "test.hh"
#include "thread_fixture.hh"
#include "track_recorder.hh"

#include <string>
#include <utility>
#include <vector>

namespace
{

// 2026-12-26 10:00:00, the start of a block
constexpr uint32_t kUtc = 1798279200;
constexpr uint32_t kSecondsPerDay = 24 * 60 * 60;
constexpr auto kBlock = PositionAverager::BlockSeconds(WorkoutMode::kRunning);
static_assert(kUtc % kBlock == 0);
// 3 m/s, i.e., moving
constexpr auto kMovingKnots = 5.83f;

constexpr GpsPosition kPosition {59.3293f, 18.0686f};

// In positions
constexpr auto kPerWrite = TrackRecorder::kSecondsPerWrite / kBlock;

using Files = std::vector<std::pair<std::string, std::string>>;

class Fixture : public ThreadFixture
{
public:
    // With files which exist before the recorder starts
    explicit Fixture(const Files& files = {})
    {
        mock_filesystem::Clear();
        for (const auto& [path, contents] : files)
        {
            mock_filesystem::SetFile(path, contents);
        }

        state.Set<AS::gps::position>({.position = kPosition, .speed = kMovingKnots});
        SetThread(&recorder);
        recorder.Start("track_recorder");
        RunLoopWhileReady();
    }

    ~Fixture()
    {
        mock_filesystem::Clear();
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

    // Moving, unless the speed (in knots) is given
    void SetPosition(GpsData data, float speed = kMovingKnots)
    {
        data.speed = speed;
        state.Set<AS::gps::position>(data);
        RunLoopWhileReady();
    }

    // The time from the GPS, for the current position
    void SetUtc(uint32_t value)
    {
        utc = value;
        state.Set<AS::gps::utc>(utc);
        RunLoopWhileReady();
    }

    // As the accelerometer handler
    void AddSteps(uint32_t steps)
    {
        state.Set<AS::steps>(state.Get<AS::steps>() + steps);
    }

    // A sample each second
    void RecordSeconds(uint32_t seconds)
    {
        for (auto i = 0u; i < seconds; i++)
        {
            SetUtc(utc + 1);
        }
    }

    // A block of samples for each position, which are averaged as it's done
    void Record(uint32_t positions)
    {
        RecordSeconds(positions * kBlock);
    }

    // A finished workout, long enough to be kept
    void RecordWorkout()
    {
        SetFix(true);
        SetWorkout(WorkoutControl::kRunning);
        Record(kPerWrite);
        SetWorkout(WorkoutControl::kOff);
    }

    std::string Read(std::string_view path)
    {
        const auto data = filesystem.ReadFile(path).value_or(std::vector<std::byte> {});

        return {reinterpret_cast<const char*>(data.data()), data.size()};
    }

    std::vector<TrackPoint> Points(std::string_view path)
    {
        auto reader = TrackFileReader::Open(filesystem, path);
        REQUIRE(reader);

        std::vector<TrackPoint> out;
        while (const auto point = reader->ReadNext())
        {
            out.push_back(*point);
        }

        return out;
    }

    size_t Positions(std::string_view path)
    {
        return Points(path).size();
    }

    // The files in a directory
    std::vector<std::string> List(std::string_view directory)
    {
        std::vector<std::string> out;
        for (const auto& entry : filesystem.ListDirectory(directory))
        {
            if (!entry.is_directory)
            {
                out.push_back(entry.name);
            }
        }

        return out;
    }

    ApplicationState state;
    Filesystem filesystem {"/lfs"};
    TrackRecorder recorder {state, filesystem};
    // So that the first sample starts a block
    uint32_t utc {kUtc - 1};
};

// The middle of a block, where its average is
constexpr uint32_t
PointUtc(uint32_t point)
{
    return kUtc + point * kBlock + kBlock / 2;
}

using Names = std::vector<std::string>;

} // namespace

TEST_SUITE_BEGIN("track_recorder");

TEST_CASE_FIXTURE(Fixture, "a workout is recorded to a file")
{
    GIVEN("a running workout with a fix")
    {
        SetPosition({.position = kPosition, .altitude = 25.5f, .hdop = 1.5f});
        SetFix(true);
        SetWorkout(WorkoutControl::kRunning);

        WHEN("less than a minute has been recorded")
        {
            Record(kPerWrite - 1);

            THEN("nothing is written yet")
            {
                CHECK(List("tracks/current").empty());
            }

            AND_WHEN("it's stopped")
            {
                SetWorkout(WorkoutControl::kOff);

                THEN("it's thrown away")
                {
                    CHECK(List("tracks/current").empty());
                    CHECK(List("tracks").empty());
                }

                AND_WHEN("another workout is recorded")
                {
                    RecordWorkout();

                    THEN("nothing from the first one is included")
                    {
                        CHECK(Positions("tracks/20261226a.trk") == kPerWrite);
                    }
                }
            }
        }

        WHEN("a minute has been recorded")
        {
            Record(kPerWrite);

            THEN("it's written to a file named from the date")
            {
                CHECK(List("tracks/current") == Names {"20261226a.trk"});
                CHECK(List("tracks").empty());
                CHECK(Positions("tracks/current/20261226a.trk") == kPerWrite);
            }

            THEN("the points have the averaged time, position, altitude and HDOP")
            {
                const auto points = Points("tracks/current/20261226a.trk");
                auto expected = TrackPoint {
                    .utc = PointUtc(0), .position = kPosition, .altitude = 25.5f, .hdop = 1.5f};
                CHECK(points[0] == expected);
                expected.utc = PointUtc(1);
                CHECK(points[1] == expected);
            }

            AND_WHEN("it continues")
            {
                Record(kPerWrite + 10);

                THEN("the file is written a minute at a time")
                {
                    CHECK(Positions("tracks/current/20261226a.trk") == 2 * kPerWrite);
                }

                AND_WHEN("it's stopped")
                {
                    SetWorkout(WorkoutControl::kOff);

                    THEN("the rest is written, and the file is moved")
                    {
                        CHECK(List("tracks/current").empty());
                        CHECK(List("tracks") == Names {"20261226a.trk"});
                        CHECK(Positions("tracks/20261226a.trk") == 2 * kPerWrite + 10);
                    }
                }
            }
        }
    }

    GIVEN("an unknown altitude and HDOP")
    {
        SetPosition({.position = {-33.4489f, -70.6693f}});

        WHEN("a workout is recorded")
        {
            RecordWorkout();

            THEN("they are unknown in the track")
            {
                CHECK(Points("tracks/20261226a.trk")[0] ==
                      TrackPoint {.utc = PointUtc(0), .position = {-33.4489f, -70.6693f}});
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the steps are recorded with the positions")
{
    // Before the workout, and nothing the recorder should use
    AddSteps(1000);
    state.Set<AS::workout::steps>(500);

    SetFix(true);
    SetWorkout(WorkoutControl::kRunning);
    Record(1);
    AddSteps(10);
    Record(1);
    AddSteps(12);
    Record(kPerWrite - 2);

    const auto points = Points("tracks/current/20261226a.trk");
    CHECK(points[0].steps == 0);
    CHECK(points[1].steps == 10);
    CHECK(points[2].steps == 22);
    CHECK(points.back().steps == 22);

    WHEN("walking during a pause")
    {
        AddSteps(3);
        SetWorkout(WorkoutControl::kPaused);
        AddSteps(100);
        Record(5);
        AddSteps(100);
        SetWorkout(WorkoutControl::kRunning);
        AddSteps(5);
        Record(1);
        SetWorkout(WorkoutControl::kOff);

        THEN("those steps aren't included")
        {
            CHECK(Points("tracks/20261226a.trk").back().steps == 30);
        }
    }

    WHEN("the fix is lost for a while")
    {
        SetFix(false);
        AddSteps(50);
        Record(5);
        SetFix(true);
        Record(1);
        SetWorkout(WorkoutControl::kOff);

        THEN("the steps without a fix are included")
        {
            CHECK(Points("tracks/20261226a.trk").back().steps == 72);
        }
    }

    WHEN("another workout is recorded")
    {
        SetWorkout(WorkoutControl::kOff);
        AddSteps(100);
        SetWorkout(WorkoutControl::kRunning);
        AddSteps(7);
        Record(kPerWrite);

        THEN("it starts from zero")
        {
            CHECK(Points("tracks/current/20261226b.trk")[0].steps == 7);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "only new positions during workouts are recorded")
{
    GIVEN("a fix, but no workout")
    {
        SetFix(true);
        Record(2 * kPerWrite);

        THEN("nothing is recorded")
        {
            CHECK(List("tracks/current").empty());
        }

        WHEN("a workout is started")
        {
            SetWorkout(WorkoutControl::kRunning);
            Record(kPerWrite);

            THEN("it starts with the next position")
            {
                CHECK(Points("tracks/current/20261226a.trk")[0].utc == PointUtc(2 * kPerWrite));
            }
        }
    }

    GIVEN("a recorded workout")
    {
        SetFix(true);
        SetWorkout(WorkoutControl::kRunning);
        Record(kPerWrite);

        WHEN("the position is updated without a new time")
        {
            for (auto i = 0u; i < kPerWrite; i++)
            {
                SetPosition({.position = {59.0f + i, 18.0f}});
            }

            THEN("nothing more is recorded")
            {
                SetWorkout(WorkoutControl::kOff);
                CHECK(Positions("tracks/20261226a.trk") == kPerWrite);
            }
        }

        WHEN("the fix is lost for a while")
        {
            SetFix(false);
            Record(20);
            SetFix(true);
            Record(5);

            THEN("only the positions with a fix are recorded")
            {
                SetWorkout(WorkoutControl::kOff);
                CHECK(Positions("tracks/20261226a.trk") == kPerWrite + 5);
            }
        }

        WHEN("it's paused")
        {
            Record(10);
            SetWorkout(WorkoutControl::kPaused);

            THEN("what's recorded is written directly")
            {
                CHECK(Positions("tracks/current/20261226a.trk") == kPerWrite + 10);
            }

            AND_WHEN("it's resumed after a while")
            {
                Record(2 * kPerWrite);
                SetWorkout(WorkoutControl::kRunning);
                Record(5);
                SetWorkout(WorkoutControl::kOff);

                THEN("it continues in the same file, without the pause")
                {
                    CHECK(List("tracks") == Names {"20261226a.trk"});
                    CHECK(Positions("tracks/20261226a.trk") == kPerWrite + 15);
                }
            }

            AND_WHEN("it's stopped")
            {
                SetWorkout(WorkoutControl::kOff);

                THEN("the file is moved")
                {
                    CHECK(List("tracks") == Names {"20261226a.trk"});
                    CHECK(List("tracks/current").empty());
                }
            }
        }
    }

    GIVEN("a workout which is paused during the first minute")
    {
        SetFix(true);
        SetWorkout(WorkoutControl::kRunning);
        Record(kPerWrite - 1);
        SetWorkout(WorkoutControl::kPaused);

        THEN("nothing is written, since it might be too short to keep")
        {
            CHECK(List("tracks/current").empty());
        }

        AND_WHEN("it's resumed")
        {
            SetWorkout(WorkoutControl::kRunning);
            Record(1);

            THEN("the part before the pause is included")
            {
                CHECK(Positions("tracks/current/20261226a.trk") == kPerWrite);
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the positions are averaged")
{
    SetFix(true);
    SetWorkout(WorkoutControl::kRunning);
    Record(kPerWrite);

    WHEN("the position jitters during a block")
    {
        for (const auto east : {0.0002f, -0.0002f, 0.0001f, -0.0001f, 0.0f})
        {
            SetPosition({.position = {kPosition.latitude, kPosition.longitude + east}});
            RecordSeconds(1);
        }
        SetWorkout(WorkoutControl::kOff);

        THEN("the average is recorded")
        {
            const auto points = Points("tracks/20261226a.trk");
            REQUIRE(points.size() == kPerWrite + 1);
            CHECK(points.back().position.latitude == kPosition.latitude);
            CHECK(points.back().position.longitude ==
                  doctest::Approx(kPosition.longitude).epsilon(1e-6));
        }
    }

    WHEN("standing still")
    {
        SetPosition({.position = kPosition}, 0.5f);
        Record(kPerWrite);
        SetPosition({.position = kPosition});
        Record(1);
        SetWorkout(WorkoutControl::kOff);

        THEN("only the moving positions are recorded")
        {
            CHECK(Positions("tracks/20261226a.trk") == kPerWrite + 1);
        }
    }

    WHEN("moving again after standing still for a while")
    {
        SetPosition({.position = kPosition}, 0);
        Record(kPerWrite - 1);
        SetPosition({.position = kPosition});
        Record(1);

        THEN("it's written after a minute, including the time standing still")
        {
            CHECK(Positions("tracks/current/20261226a.trk") == kPerWrite + 1);
        }
    }

    WHEN("it's stopped in the middle of a block")
    {
        RecordSeconds(2);
        SetWorkout(WorkoutControl::kOff);

        THEN("that part of the block is averaged too")
        {
            const auto points = Points("tracks/20261226a.trk");
            REQUIRE(points.size() == kPerWrite + 1);
            CHECK(points.back().utc == kUtc + kPerWrite * kBlock);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the mode selects what's recorded")
{
    constexpr auto kSeconds = TrackRecorder::kSecondsPerWrite;

    SetFix(true);

    WHEN("cycling")
    {
        state.Set<AS::workout::mode>(WorkoutMode::kCycling);
        SetWorkout(WorkoutControl::kRunning);
        AddSteps(10);
        RecordSeconds(kSeconds);

        THEN("the averages are over shorter blocks, and without steps")
        {
            const auto points = Points("tracks/current/20261226a.trk");
            REQUIRE(points.size() == kSeconds / 2);
            CHECK(points[0] == TrackPoint {.utc = kUtc, .position = kPosition});
            CHECK(points.back() == TrackPoint {.utc = kUtc + kSeconds - 2, .position = kPosition});
        }
    }

    WHEN("it's raw, and changed during the workout")
    {
        state.Set<AS::workout::mode>(WorkoutMode::kRaw);
        SetWorkout(WorkoutControl::kRunning);
        state.Set<AS::workout::mode>(WorkoutMode::kCycling);
        AddSteps(10);
        // Standing still
        SetPosition({.position = kPosition}, 0);
        RecordSeconds(kSeconds);

        THEN("all positions are recorded, with the steps")
        {
            const auto points = Points("tracks/current/20261226a.trk");
            REQUIRE(points.size() == kSeconds);
            for (auto i = 0u; i < points.size(); i++)
            {
                CHECK(points[i] ==
                      TrackPoint {.utc = kUtc + i, .position = kPosition, .steps = 10});
            }
        }

        AND_WHEN("another workout is recorded")
        {
            SetWorkout(WorkoutControl::kOff);
            SetPosition({.position = kPosition});
            SetWorkout(WorkoutControl::kRunning);
            RecordSeconds(kSeconds);

            THEN("it has the new mode")
            {
                CHECK(Positions("tracks/current/20261226b.trk") == kSeconds / 2);
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a workout without moving isn't kept")
{
    SetPosition({.position = kPosition}, 0);
    SetFix(true);
    SetWorkout(WorkoutControl::kRunning);
    Record(2 * kPerWrite);
    CHECK(List("tracks/current").empty());

    WHEN("it's stopped")
    {
        SetWorkout(WorkoutControl::kOff);

        THEN("it's thrown away")
        {
            CHECK(List("tracks/current").empty());
            CHECK(List("tracks").empty());
        }
    }

    WHEN("moving at last")
    {
        SetPosition({.position = kPosition});
        Record(1);

        THEN("it's written directly")
        {
            CHECK(Positions("tracks/current/20261226a.trk") == 1);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a recorded run is stored as its averaged positions")
{
    const auto samples = recorded_run::Samples();
    const auto averages = recorded_run::Averages(samples, kUtc);

    SetFix(true);
    SetWorkout(WorkoutControl::kRunning);
    for (auto i = 0u; i < samples.size(); i++)
    {
        state.Set<AS::gps::position>(recorded_run::ToGpsData(samples, i));
        SetUtc(kUtc + samples[i].second);
    }
    SetWorkout(WorkoutControl::kOff);

    const auto points = Points("tracks/20261226a.trk");
    REQUIRE(points.size() == averages.size());
    for (auto i = 0u; i < points.size(); i++)
    {
        CHECK(points[i].utc == averages[i].utc);
        CHECK(points[i].position == averages[i].position);
    }

    // The distance that Gadgetbridge gets, the same as in the WorkoutHandler
    const auto length = recorded_run::Length(points, [](const auto& p) { return p.position; });
    CHECK(length == doctest::Approx(recorded_run::kMeasuredDistance).epsilon(0.02));
}

TEST_CASE_FIXTURE(Fixture, "each workout gets a new name")
{
    WHEN("there are several workouts on one day")
    {
        RecordWorkout();
        RecordWorkout();
        RecordWorkout();

        THEN("they are named with letters")
        {
            CHECK(List("tracks") == Names {"20261226a.trk", "20261226b.trk", "20261226c.trk"});
        }

        AND_WHEN("there's one on the next day")
        {
            SetUtc(utc + kSecondsPerDay);
            RecordWorkout();

            THEN("it starts from a again")
            {
                CHECK(List("tracks").back() == "20261227a.trk");
            }
        }

        AND_WHEN("an earlier one is removed")
        {
            filesystem.Remove("tracks/20261226a.trk");
            RecordWorkout();

            THEN("its name isn't used again")
            {
                CHECK(List("tracks") == Names {"20261226b.trk", "20261226c.trk", "20261226d.trk"});
            }
        }
    }

    WHEN("a workout goes on past midnight")
    {
        SetUtc(kUtc + 14 * 60 * 60 - 10);
        RecordWorkout();

        THEN("it's named from when it started")
        {
            CHECK(List("tracks") == Names {"20261226a.trk"});
        }
    }

    WHEN("there are no letters left")
    {
        mock_filesystem::SetFile("tracks/20261226z.trk", "last");
        RecordWorkout();

        THEN("the workout isn't recorded, and the last one is kept")
        {
            CHECK(List("tracks") == Names {"20261226z.trk"});
            CHECK(Read("tracks/20261226z.trk") == "last");
        }

        AND_WHEN("it's the next day")
        {
            SetUtc(utc + kSecondsPerDay);
            RecordWorkout();

            THEN("workouts are recorded again")
            {
                CHECK(List("tracks").back() == "20261227a.trk");
            }
        }
    }
}

TEST_CASE("tracks left from a power loss are kept")
{
    GIVEN("an unfinished track, and one where nothing was written")
    {
        Fixture fixture({
            {"tracks/20261226a.trk", "a"},
            {"tracks/current/20261226b.trk", "b"},
            {"tracks/current/20261226c.trk", ""},
        });

        THEN("the unfinished one is moved at startup, and the empty one is removed")
        {
            CHECK(fixture.List("tracks/current").empty());
            CHECK(fixture.List("tracks") == Names {"20261226a.trk", "20261226b.trk"});
            CHECK(fixture.Read("tracks/20261226b.trk") == "b");
        }

        AND_WHEN("a workout is recorded")
        {
            fixture.RecordWorkout();

            THEN("it doesn't replace any of them")
            {
                CHECK(fixture.List("tracks").back() == "20261226c.trk");
                CHECK(fixture.Read("tracks/20261226b.trk") == "b");
            }
        }
    }
}

TEST_CASE("the oldest tracks are removed when the filesystem is almost full")
{
    constexpr auto kTrackSize = 100 * 1024;
    const auto contents = std::string(kTrackSize, 'x');

    Fixture fixture({
        {"tracks/20261224a.trk", contents},
        {"tracks/20261225a.trk", contents},
        {"tracks/20261225b.trk", contents},
    });

    WHEN("there's enough space for another track")
    {
        mock_filesystem::SetCapacity(TrackRecorder::kMinimumFreeSpace + 3 * kTrackSize);
        fixture.RecordWorkout();

        THEN("all are kept")
        {
            CHECK(fixture.List("tracks").size() == 4);
        }
    }

    WHEN("there's too little")
    {
        mock_filesystem::SetCapacity(TrackRecorder::kMinimumFreeSpace + 2 * kTrackSize - 1);
        fixture.RecordWorkout();

        THEN("only as many as needed are removed, with the oldest first")
        {
            CHECK(fixture.List("tracks") == Names {"20261225b.trk", "20261226a.trk"});
        }
    }

    WHEN("the space ends during a workout anyway")
    {
        fixture.SetFix(true);
        fixture.SetWorkout(WorkoutControl::kRunning);
        fixture.Record(kPerWrite);
        mock_filesystem::SetCapacity(0);
        fixture.Record(kPerWrite);

        THEN("what's written before is kept")
        {
            CHECK(fixture.Positions("tracks/current/20261226a.trk") == kPerWrite);
        }

        AND_WHEN("there's space again")
        {
            mock_filesystem::SetCapacity(2 * TrackRecorder::kMinimumFreeSpace);
            fixture.Record(kPerWrite);
            fixture.SetWorkout(WorkoutControl::kOff);

            THEN("the recording continues")
            {
                CHECK(fixture.Positions("tracks/20261226a.trk") == 2 * kPerWrite);
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a track where nothing could be written isn't kept")
{
    mock_filesystem::SetCapacity(0);

    RecordWorkout();

    CHECK(List("tracks/current").empty());
    CHECK(List("tracks").empty());
}

TEST_SUITE_END();
