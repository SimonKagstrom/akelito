#include "position_averager.hh"
#include "position_offset.hh"
#include "recorded_run.hh"
#include "test.hh"

#include <vector>

namespace
{

constexpr auto kKnotsPerMeterPerSecond = 1.943844f;
constexpr GpsPosition kStart {.latitude = 59.2936f, .longitude = 17.9565f};
// The start of a block
constexpr uint32_t kUtc = 1798279200;
constexpr auto kBlock = PositionAverager::BlockSeconds(WorkoutMode::kRunning);
static_assert(kUtc % kBlock == 0);

// Moving, unless the speed (in m/s) is given
GpsData
Sample(GpsPosition position, float speed = 3)
{
    return {.position = position, .speed = speed * kKnotsPerMeterPerSecond, .heading = 0};
}

// Offset in meters from kStart. About 111 km per degree, and half that east at 60 degrees
GpsPosition
At(float north, float east)
{
    return {.latitude = kStart.latitude + north / 111195,
            .longitude = kStart.longitude + east / (111195 * 0.5104f)};
}

// The averages of samples a second apart, from utc
std::vector<AveragedPosition>
AddAll(PositionAverager& averager, uint32_t utc, const std::vector<GpsData>& samples)
{
    std::vector<AveragedPosition> out;
    for (const auto& sample : samples)
    {
        for (const auto& average : averager.Add(utc++, sample))
        {
            out.push_back(average);
        }
    }

    return out;
}

} // namespace

TEST_SUITE_BEGIN("position_averager");

TEST_CASE("the positions of a block are averaged")
{
    PositionAverager averager {WorkoutMode::kRunning};

    GIVEN("jittering positions during a block")
    {
        const auto samples = std::vector {
            Sample(At(0, 2)), Sample(At(3, -2)), Sample(At(6, 1)), Sample(At(9, -1)), Sample(At(12, 0))};

        WHEN("all of them are added")
        {
            const auto averages = AddAll(averager, kUtc, samples);

            THEN("the block is averaged with its last second")
            {
                REQUIRE(averages.size() == 1);

                // A float has about half a meter of resolution here, which a sum of the
                // latitudes would lose
                CHECK(MetersBetween(At(6, 0), averages[0].position) < 1.0f);
                CHECK(averages[0].utc == kUtc + 2);
            }

            THEN("nothing is left")
            {
                CHECK_FALSE(averager.Flush());
            }
        }

        WHEN("only some of them are added before a flush")
        {
            const auto averages = AddAll(averager, kUtc, {samples[0], samples[1]});
            CHECK(averages.empty());

            THEN("those are averaged")
            {
                const auto average = averager.Flush();
                REQUIRE(average);
                CHECK(MetersBetween(At(1.5f, 0), average->position) < 1.0f);
                CHECK(average->utc == kUtc);

                CHECK_FALSE(averager.Flush());
            }
        }
    }

    GIVEN("nothing added")
    {
        THEN("there's nothing to flush")
        {
            CHECK_FALSE(averager.Flush());
        }
    }
}

TEST_CASE("the altitude and HDOP are averaged where they are known")
{
    PositionAverager averager {WorkoutMode::kRunning};

    auto with_both = Sample(kStart);
    with_both.altitude = 20;
    with_both.hdop = 1.0f;
    auto with_altitude = Sample(kStart);
    with_altitude.altitude = 30;

    const auto averages =
        AddAll(averager, kUtc, {with_both, with_altitude, Sample(kStart), with_both, Sample(kStart)});

    REQUIRE(averages.size() == 1);
    CHECK(averages[0].altitude == doctest::Approx(70.0f / 3));
    CHECK(averages[0].hdop == doctest::Approx(1.0f));

    WHEN("they are never known")
    {
        const auto unknown = AddAll(averager, kUtc + kBlock, std::vector(kBlock, Sample(kStart)));

        THEN("they are unknown in the average")
        {
            REQUIRE(unknown.size() == 1);
            CHECK_FALSE(unknown[0].altitude);
            CHECK_FALSE(unknown[0].hdop);
        }
    }
}

TEST_CASE("blocks standing still are dropped")
{
    PositionAverager averager {WorkoutMode::kRunning};

    WHEN("the average speed is too low")
    {
        const auto averages = AddAll(averager,
                                     kUtc,
                                     {Sample(At(0, 0), 0.4f),
                                      Sample(At(1, 0), 0.6f),
                                      Sample(At(2, 0), 0.3f),
                                      Sample(At(3, 0), 0.5f),
                                      Sample(At(4, 0), 0.4f)});

        THEN("there's no average")
        {
            CHECK(averages.empty());
            CHECK_FALSE(averager.Flush());
        }
    }

    WHEN("it's high enough, on average")
    {
        const auto averages = AddAll(averager,
                                     kUtc,
                                     {Sample(At(0, 0), 0),
                                      Sample(At(1, 0), 0.4f),
                                      Sample(At(2, 0), 0.6f),
                                      Sample(At(3, 0), 0.8f),
                                      Sample(At(4, 0), 0.8f)});

        THEN("the block is kept")
        {
            CHECK(averages.size() == 1);
        }
    }
}

TEST_CASE("the blocks follow the UTC")
{
    PositionAverager averager {WorkoutMode::kRunning};

    WHEN("starting in the middle of a block")
    {
        const auto averages =
            AddAll(averager, kUtc + 3, std::vector(2 + kBlock, Sample(At(10, 0))));

        THEN("the first block is shorter")
        {
            REQUIRE(averages.size() == 2);
            CHECK(averages[0].utc == kUtc + 3);
            CHECK(averages[1].utc == kUtc + kBlock + 2);
        }
    }

    WHEN("samples are missed")
    {
        auto averages = AddAll(averager, kUtc, {Sample(At(0, 0)), Sample(At(1, 0))});

        AND_WHEN("the next one is in a later block")
        {
            for (const auto& average : averager.Add(kUtc + 2 * kBlock + 1, Sample(At(40, 0))))
            {
                averages.push_back(average);
            }

            THEN("the earlier block is done")
            {
                REQUIRE(averages.size() == 1);
                CHECK(averages[0].utc == kUtc);
            }
        }

        AND_WHEN("the next one is the last second of a later block")
        {
            const auto both = averager.Add(kUtc + 2 * kBlock - 1, Sample(At(40, 0)));

            THEN("both blocks are done")
            {
                REQUIRE(both.size() == 2);
                CHECK(both[0].utc == kUtc);
                CHECK(both[1].utc == kUtc + 2 * kBlock - 1);
                CHECK(MetersBetween(At(40, 0), both[1].position) < 1.0f);
            }
        }
    }
}

TEST_CASE("the blocks are shorter when cycling")
{
    PositionAverager averager {WorkoutMode::kCycling};

    const auto averages = AddAll(averager,
                                 kUtc,
                                 {Sample(At(0, 0), 7),
                                  Sample(At(8, 0), 7),
                                  Sample(At(16, 0), 7),
                                  Sample(At(24, 0), 7),
                                  // Standing still
                                  Sample(At(24, 0), 0.4f),
                                  Sample(At(26, 0), 0.4f)});

    REQUIRE(averages.size() == 2);
    CHECK(MetersBetween(At(4, 0), averages[0].position) < 1.0f);
    CHECK(averages[0].utc == kUtc);
    CHECK(MetersBetween(At(20, 0), averages[1].position) < 1.0f);
    CHECK(averages[1].utc == kUtc + 2);
}

TEST_CASE("all samples are kept as they are in the raw mode")
{
    PositionAverager averager {WorkoutMode::kRaw};

    // Also when standing still
    auto samples = std::vector {
        Sample(At(0, 2)), Sample(At(3, -2)), Sample(At(3, 0), 0), Sample(At(4, 1), 0.2f)};
    samples[1].altitude = 20;
    samples[1].hdop = 1.5f;

    const auto averages = AddAll(averager, kUtc + 1, samples);

    REQUIRE(averages.size() == samples.size());
    for (auto i = 0u; i < samples.size(); i++)
    {
        CHECK(averages[i] == AveragedPosition {.position = samples[i].position,
                                               .altitude = samples[i].altitude,
                                               .hdop = samples[i].hdop,
                                               .utc = kUtc + 1 + i});
    }
    CHECK_FALSE(averager.Flush());
}

TEST_CASE("the jitter of a track is reduced")
{
    // North at 3 m/s, with a position which zigzags 2 m to the sides
    PositionAverager averager {WorkoutMode::kRunning};
    std::vector<GpsData> samples;
    for (auto i = 0u; i < 20 * kBlock; i++)
    {
        samples.push_back(Sample(At(3.0f * i, i % 2 == 0 ? 2 : -2)));
    }

    float raw = 0;
    for (auto i = 1u; i < samples.size(); i++)
    {
        raw += MetersBetween(samples[i - 1].position, samples[i].position);
    }

    const auto averages = AddAll(averager, kUtc, samples);
    REQUIRE(averages.size() == 20);
    float averaged = 0;
    for (auto i = 1u; i < averages.size(); i++)
    {
        averaged += MetersBetween(averages[i - 1].position, averages[i].position);
    }

    // The straight line between the first and the last average is 19 blocks
    CHECK(raw > 3 * 99 * 1.3f);
    CHECK(averaged == doctest::Approx(3 * 19 * kBlock).epsilon(0.01));
}

TEST_CASE("a recorded run gets close to its measured distance")
{
    const auto samples = recorded_run::Samples();
    REQUIRE(samples.size() == 3705);

    const auto averages = recorded_run::Averages(samples, kUtc);
    const auto raw = recorded_run::Length(samples, [](const auto& s) { return s.position; });
    const auto averaged =
        recorded_run::Length(averages, [](const auto& a) { return a.position; });

    // A fifth of the points, and the jitter is mostly gone
    CHECK(averages.size() == doctest::Approx(samples.size() / kBlock).epsilon(0.01));
    CHECK(raw > recorded_run::kMeasuredDistance * 1.05f);
    CHECK(averaged == doctest::Approx(recorded_run::kMeasuredDistance).epsilon(0.02));
}

TEST_SUITE_END();
