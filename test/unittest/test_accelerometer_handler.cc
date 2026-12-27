#include "accelerometer_handler.hh"
#include "hal/mock/mock_accelerometer.hh"
#include "job_pool_thread.hh"
#include "mock_event_notifier.hh"
#include "test.hh"
#include "thread_fixture.hh"

#include <cmath>
#include <numbers>
#include <vector>

namespace
{

using Configuration = MockAccelerometer::Configuration;
using Mode = MockAccelerometer::Mode;
using Rate = hal::IAccelerometer::Rate;
using Sample = hal::IAccelerometer::Sample;

constexpr Sample kFlat {0, 0, 1000};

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

    // A full batch at the watermark, at rest at a level
    static std::vector<Sample> Batch(Sample level = kFlat)
    {
        return std::vector<Sample>(AccelerometerHandler::kStepWatermark, level);
    }

    // A batch at rest, except for one sample which differs by delta on one axis
    static std::vector<Sample> BatchWithPeak(int16_t Sample::* axis, int16_t delta)
    {
        auto samples = Batch();

        samples[samples.size() / 2].*axis += delta;

        return samples;
    }

    // As the driver, after the interrupt
    void Deliver(hal::IAccelerometer::Events events)
    {
        pending = events;
        REQUIRE(notifier);
        notifier->Notify();
        RunLoopWhileReady();
    }

    // Swinging the arm at 2 Hz (steps per second), in full batches
    void Walk(unsigned batches)
    {
        for (auto b = 0u; b < batches; b++)
        {
            std::vector<Sample> samples;

            for (auto i = 0u; i < AccelerometerHandler::kStepWatermark; i++)
            {
                const auto t = static_cast<float>(walk_samples++) / 12.5f;
                const auto v = 300.0f * std::sin(2 * std::numbers::pi_v<float> * 2 * t);

                samples.push_back(
                    {0, static_cast<int16_t>(200 + v / 2), static_cast<int16_t>(1000 + v)});
            }
            DeliverSamples(std::move(samples));
        }
    }

    void DeliverSamples(std::vector<Sample> samples)
    {
        batch = std::move(samples);
        Deliver({.samples = batch});
    }

    // Local time, with the current timezone. Day 0 is kMidnight
    void SetLocalTime(uint32_t day, uint32_t hour, uint32_t minute = 0)
    {
        const auto local = kMidnight + day * 24 * 60 * 60 + hour * 60 * 60 + minute * 60;

        // Not listened to, but used for the next batch
        state.Set<AS::clock>(local - state.Get<AS::timezone>() * 60);
    }

    uint32_t Steps()
    {
        return state.Get<AS::steps_since_midnight>();
    }

    uint32_t TotalSteps()
    {
        return state.Get<AS::steps>();
    }

    void SetStandbyMode(bool standby_mode)
    {
        state.Set<AS::standby_mode>(standby_mode);
        RunLoopWhileReady();
    }

    bool InMotion()
    {
        return state.Get<AS::in_motion>();
    }

    unsigned CollectMotionMessages()
    {
        auto count = 0u;

        mailbox->Collect().On<MSG::motion_detected>([&count]() { count++; });

        return count;
    }

    unsigned CollectFaceUpMessages()
    {
        auto count = 0u;

        face_up_mailbox->Collect().On<MSG::turned_face_up>([&count]() { count++; });

        return count;
    }

    // The steps of each MSG::send_steps since the last call
    std::vector<uint32_t> CollectSentSteps()
    {
        std::vector<uint32_t> out;

        steps_mailbox->Collect().On<MSG::send_steps>([&out](auto msg) { out.push_back(msg->steps); });

        return out;
    }

    // The times instead of the steps
    std::vector<uint32_t> CollectSentTimes()
    {
        std::vector<uint32_t> out;

        steps_mailbox->Collect().On<MSG::send_steps>([&out](auto msg) { out.push_back(msg->utc); });

        return out;
    }

    MockAccelerometer accelerometer;
    IEventNotifier* notifier {nullptr};
    std::vector<Configuration> configurations;
    // Returned by the next Process(), and the storage of its samples
    hal::IAccelerometer::Events pending;
    std::vector<Sample> batch;
    unsigned walk_samples {0};

    std::unique_ptr<trompeloeil::expectation> attach_calls {
        NAMED_ALLOW_CALL(accelerometer, AttachNotifier(_))
            .LR_SIDE_EFFECT(notifier = &_1)
            .RETURN(ListenerCookie())};
    std::unique_ptr<trompeloeil::expectation> configure_calls {
        NAMED_ALLOW_CALL(accelerometer, Configure(_))
            .LR_SIDE_EFFECT(configurations.push_back(_1))};
    std::unique_ptr<trompeloeil::expectation> process_calls {
        NAMED_ALLOW_CALL(accelerometer, Process()).LR_RETURN(std::exchange(pending, {}))};

    ApplicationState state;
    PostOffice<MSG::AllMessages> post_office;
    NullEventNotifier mailbox_notifier;
    std::unique_ptr<Mailbox<MSG::AllMessages>> mailbox {
        post_office.Subscribe<MSG::motion_detected>(mailbox_notifier)};
    std::unique_ptr<Mailbox<MSG::AllMessages>> steps_mailbox {
        post_office.Subscribe<MSG::send_steps>(mailbox_notifier)};

    std::unique_ptr<Mailbox<MSG::AllMessages>> face_up_mailbox {
        post_office.Subscribe<MSG::turned_face_up>(mailbox_notifier)};

    std::unique_ptr<AccelerometerHandler> handler_owner {
        std::make_unique<AccelerometerHandler>(accelerometer, state, post_office)};

    JobPoolThread job_pool;
};

} // namespace

TEST_SUITE_BEGIN("accelerometer_handler");

TEST_CASE_FIXTURE(Fixture, "samples are streamed at startup")
{
    REQUIRE(configurations.size() == 1);

    const auto& configuration = configurations.back();
    CHECK(configuration.mode == Mode::kStreaming);
    CHECK(configuration.rate == AccelerometerHandler::kStepRate);
    CHECK(configuration.watermark == AccelerometerHandler::kStepWatermark);
    // No motion interrupts, which would wake up on every movement
    CHECK(configuration.motion_threshold_mg == 0);
    REQUIRE(configuration.face_up);
    CHECK(configuration.face_up->max_tilt_mg == AccelerometerHandler::kFaceUp.max_tilt_mg);
    CHECK(configuration.face_up->duration == AccelerometerHandler::kFaceUp.duration);

    // Until a batch shows otherwise
    CHECK(InMotion());
}

TEST_CASE_FIXTURE(Fixture, "in_motion follows the range of the samples")
{
    WHEN("a batch is at rest")
    {
        DeliverSamples(Batch());

        THEN("it's not in motion")
        {
            CHECK_FALSE(InMotion());
        }

        AND_WHEN("a batch moves on any axis, in any direction")
        {
            for (auto axis : {&Sample::x, &Sample::y, &Sample::z})
            {
                for (auto sign : {-1, 1})
                {
                    CAPTURE(sign);
                    DeliverSamples(Batch());
                    REQUIRE_FALSE(InMotion());

                    DeliverSamples(BatchWithPeak(
                        axis, static_cast<int16_t>(sign * (AccelerometerHandler::kMotionRangeMg + 1))));
                    CHECK(InMotion());
                }
            }

            THEN("it's in motion")
            {
                CHECK(InMotion());
            }

            AND_WHEN("the next batch is at rest again")
            {
                DeliverSamples(Batch());

                THEN("it's not in motion")
                {
                    CHECK_FALSE(InMotion());
                }
            }
        }

        AND_WHEN("a batch moves just within the range")
        {
            DeliverSamples(BatchWithPeak(&Sample::y, AccelerometerHandler::kMotionRangeMg));

            THEN("it's not in motion")
            {
                CHECK_FALSE(InMotion());
            }
        }

        AND_WHEN("the next batch is at rest at another level")
        {
            DeliverSamples(Batch({0, 500, 866}));

            THEN("the change between the batches is motion")
            {
                CHECK(InMotion());
            }

            AND_WHEN("it stays there")
            {
                DeliverSamples(Batch({0, 500, 866}));

                THEN("it's not in motion")
                {
                    CHECK_FALSE(InMotion());
                }
            }
        }

        AND_WHEN("there are no samples")
        {
            DeliverSamples(BatchWithPeak(&Sample::x, 500));
            REQUIRE(InMotion());
            Deliver({});

            THEN("it's unchanged")
            {
                CHECK(InMotion());
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "standby mode only detects motion")
{
    DeliverSamples(Batch());
    REQUIRE_FALSE(InMotion());

    SetStandbyMode(true);

    REQUIRE(configurations.size() == 2);
    const auto& configuration = configurations.back();
    CHECK(configuration.mode == Mode::kMotionDetection);
    CHECK(configuration.rate == AccelerometerHandler::kStandbyRate);
    CHECK(configuration.motion_threshold_mg == AccelerometerHandler::kStandbyMotionThresholdMg);
    CHECK(configuration.motion_duration == AccelerometerHandler::kStandbyMotionDuration);

    WHEN("motion is detected")
    {
        Deliver({.motion = true});

        THEN("it's reported, and in motion")
        {
            CHECK(CollectMotionMessages() == 1);
            CHECK(InMotion());
        }
    }

    WHEN("the accelerometer fails")
    {
        Deliver({.motion = true, .failed = true});

        THEN("nothing is reported")
        {
            CHECK(CollectMotionMessages() == 0);
            CHECK_FALSE(InMotion());
        }
    }

    WHEN("standby mode is left")
    {
        SetStandbyMode(false);

        THEN("samples are streamed again, and it's in motion until shown otherwise")
        {
            REQUIRE(configurations.size() == 3);
            CHECK(configurations.back().mode == Mode::kStreaming);
            CHECK(configurations.back().rate == AccelerometerHandler::kStepRate);
            CHECK(InMotion());
        }

        AND_WHEN("a batch is at rest, at another level than before standby mode")
        {
            DeliverSamples(Batch({0, 500, 866}));

            THEN("the samples from before aren't compared with")
            {
                CHECK_FALSE(InMotion());
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "turning the watch to face up is reported")
{
    WHEN("samples are delivered without it")
    {
        DeliverSamples(Batch());

        THEN("it's not reported")
        {
            CHECK(CollectFaceUpMessages() == 0);
        }
    }

    WHEN("it's turned to face up twice")
    {
        Deliver({.turned_face_up = true});
        Deliver({.turned_face_up = true});

        THEN("it's reported each time")
        {
            CHECK(CollectFaceUpMessages() == 2);
        }
    }

    WHEN("standby mode is entered")
    {
        SetStandbyMode(true);

        THEN("it's not detected")
        {
            CHECK_FALSE(configurations.back().face_up);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "motion isn't reported outside standby mode")
{
    Deliver({.motion = true});

    CHECK(CollectMotionMessages() == 0);
}

TEST_CASE_FIXTURE(Fixture, "steps are counted when walking")
{
    DeliverSamples(Batch());
    REQUIRE(Steps() == 0);
    REQUIRE(TotalSteps() == 0);

    // 4 batches of 6.4s, i.e., about 51 steps
    Walk(4);

    CHECK(Steps() >= 45);
    CHECK(Steps() <= 55);
    CHECK(TotalSteps() == Steps());
}

TEST_CASE_FIXTURE(Fixture, "the steps are kept during the day")
{
    SetLocalTime(0, 8);
    Walk(4);
    const auto steps = Steps();
    REQUIRE(steps > 0);

    SetLocalTime(0, 23, 59);
    DeliverSamples(Batch());

    CHECK(Steps() == steps);
}

TEST_CASE_FIXTURE(Fixture, "the steps are reset at local midnight")
{
    WHEN("in UTC")
    {
        SetLocalTime(0, 23, 50);
        Walk(4);
        REQUIRE(Steps() > 0);
        const auto total = TotalSteps();

        SetLocalTime(1, 0, 1);
        DeliverSamples(Batch());

        THEN("they are reset, but not the total")
        {
            CHECK(Steps() == 0);
            CHECK(TotalSteps() == total);
        }

        AND_WHEN("walking on the new day")
        {
            Walk(4);

            THEN("they are counted again, and the total continues")
            {
                CHECK(Steps() > 0);
                CHECK(TotalSteps() == total + Steps());
            }
        }
    }

    WHEN("west of UTC")
    {
        state.Set<AS::timezone>(-2 * 60);
        SetLocalTime(0, 21, 50);
        Walk(4);
        const auto steps = Steps();
        REQUIRE(steps > 0);

        AND_WHEN("it's midnight in UTC")
        {
            SetLocalTime(0, 22, 10);
            DeliverSamples(Batch());

            THEN("they are kept")
            {
                CHECK(Steps() == steps);
            }
        }

        AND_WHEN("it's midnight locally")
        {
            SetLocalTime(1, 0, 10);
            DeliverSamples(Batch());

            THEN("they are reset")
            {
                CHECK(Steps() == 0);
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the steps before the time is known are one day")
{
    REQUIRE(state.Get<AS::clock>() == 0);
    Walk(4);
    const auto steps = Steps();
    REQUIRE(steps > 0);

    WHEN("time passes without a known time")
    {
        DeliverSamples(Batch());
        DeliverSamples(Batch());

        THEN("they are kept")
        {
            CHECK(Steps() == steps);
        }
    }

    WHEN("the time becomes known")
    {
        SetLocalTime(0, 12);
        DeliverSamples(Batch());

        THEN("they are reset, since that's another day")
        {
            CHECK(Steps() == 0);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the steps are reset after standby mode, if midnight passed")
{
    SetLocalTime(0, 22);
    Walk(4);
    const auto steps = Steps();
    REQUIRE(steps > 0);

    SetStandbyMode(true);

    WHEN("standby mode ends the same day")
    {
        SetLocalTime(0, 23, 30);
        SetStandbyMode(false);
        DeliverSamples(Batch());

        THEN("they are kept")
        {
            CHECK(Steps() == steps);
        }
    }

    WHEN("standby mode ends the next day")
    {
        SetLocalTime(1, 7);

        THEN("they are kept while in standby mode")
        {
            Deliver({.motion = true});
            CHECK(Steps() == steps);
        }

        AND_WHEN("standby mode ends")
        {
            SetStandbyMode(false);
            DeliverSamples(Batch());

            THEN("they are reset")
            {
                CHECK(Steps() == 0);
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the steps are sent to the phone every ten minutes")
{
    using Sent = std::vector<uint32_t>;

    WHEN("the time is unknown")
    {
        Walk(4);
        const auto steps = Steps();
        REQUIRE(steps > 0);

        THEN("nothing is sent")
        {
            CHECK(CollectSentSteps().empty());
        }

        AND_WHEN("the time becomes known")
        {
            SetLocalTime(0, 8, 3);
            DeliverSamples(Batch());

            THEN("the steps so far are sent")
            {
                CHECK(CollectSentSteps() == Sent {steps});
            }
        }
    }

    WHEN("the time is known")
    {
        SetLocalTime(0, 8, 3);
        DeliverSamples(Batch());
        REQUIRE(CollectSentSteps() == Sent {0});

        AND_WHEN("walking within the same ten minutes")
        {
            Walk(4);
            REQUIRE(Steps() > 0);
            SetLocalTime(0, 8, 9);
            DeliverSamples(Batch());
            const auto sent_within = CollectSentSteps();

            THEN("nothing is sent")
            {
                CHECK(sent_within.empty());
            }

            AND_WHEN("the clock passes the next ten minutes")
            {
                SetLocalTime(0, 8, 10);
                DeliverSamples(Batch());
                // Including the boundary batch
                const auto steps = Steps();
                const auto sent = CollectSentSteps();

                THEN("the steps are sent")
                {
                    CHECK(sent == Sent {steps});
                }

                AND_WHEN("walking again until the next ten minutes")
                {
                    Walk(2);
                    SetLocalTime(0, 8, 25);
                    DeliverSamples(Batch());
                    const auto more_steps = Steps() - steps;
                    REQUIRE(more_steps > 0);

                    THEN("only the new steps are sent")
                    {
                        CHECK(CollectSentSteps() == Sent {more_steps});
                    }
                }

                AND_WHEN("there are no steps until the next ten minutes")
                {
                    SetLocalTime(0, 8, 20);
                    DeliverSamples(Batch());

                    THEN("zero steps are sent")
                    {
                        CHECK(CollectSentSteps() == Sent {0});
                    }
                }
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the steps are sent with the start of their ten minutes")
{
    using Times = std::vector<uint32_t>;

    const auto send_at = [this](uint32_t day, uint32_t hour, uint32_t minute) {
        SetLocalTime(day, hour, minute);
        DeliverSamples(Batch());

        return CollectSentTimes();
    };
    const auto utc = [](uint32_t hour, uint32_t minute) {
        return kMidnight + hour * 60 * 60 + minute * 60;
    };

    // Before the time was known
    CHECK(send_at(0, 21, 33) == Times {0});
    CHECK(send_at(0, 21, 40) == Times {utc(21, 30)});

    WHEN("the clock is adjusted back over the last ten minutes")
    {
        CHECK(send_at(0, 21, 39).empty());

        THEN("they aren't sent twice")
        {
            CHECK(send_at(0, 21, 41).empty());
            CHECK(send_at(0, 21, 50) == Times {utc(21, 40)});
        }
    }

    WHEN("the day ends")
    {
        CHECK(send_at(0, 23, 50) == Times {utc(21, 40)});

        THEN("the last ones are from that day")
        {
            CHECK(send_at(1, 0, 0) == Times {utc(23, 50)});
        }
    }

    WHEN("there's a night in between")
    {
        SetStandbyMode(true);
        SetLocalTime(1, 7);
        SetStandbyMode(false);
        DeliverSamples(Batch());

        THEN("they are from the evening")
        {
            CHECK(CollectSentTimes() == Times {utc(21, 40)});
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the steps before midnight are sent, although reset")
{
    SetLocalTime(0, 23, 55);
    DeliverSamples(Batch());
    CollectSentSteps();

    Walk(4);
    const auto steps = Steps();
    REQUIRE(steps > 0);

    SetLocalTime(1, 0, 1);
    DeliverSamples(Batch());

    CHECK(Steps() == 0);
    CHECK(CollectSentSteps() == std::vector<uint32_t> {steps});
}

TEST_CASE_FIXTURE(Fixture, "the steps before standby mode are sent after it")
{
    SetLocalTime(0, 22);
    DeliverSamples(Batch());
    CollectSentSteps();

    Walk(4);
    const auto steps = Steps();
    REQUIRE(steps > 0);

    SetStandbyMode(true);
    SetLocalTime(1, 7);
    Deliver({.motion = true});

    THEN("nothing is sent while in standby mode")
    {
        CHECK(CollectSentSteps().empty());
    }

    WHEN("standby mode ends")
    {
        SetStandbyMode(false);
        DeliverSamples(Batch());

        THEN("the steps are sent once")
        {
            CHECK(CollectSentSteps() == std::vector<uint32_t> {steps});
        }
    }
}

TEST_SUITE_END();
