#include "hal/mock/mock_pwm.hh"
#include "job_pool_thread.hh"
#include "test.hh"
#include "thread_fixture.hh"
#include "vibrator_handler.hh"

#include <array>
#include <utility>
#include <vector>

using Event = MSG::NavigationEvent;
using Strengths = std::vector<uint8_t>;

namespace
{

constexpr auto kMedium = Vibration::DutyCycle(Vibration::Strength::kMedium);
constexpr auto kHigh = Vibration::DutyCycle(Vibration::Strength::kHigh);

constexpr auto kShort = VibratorHandler::kNavigationShortOn;
constexpr auto kLong = VibratorHandler::kNavigationLongOn;
constexpr auto kGap = VibratorHandler::kNavigationGap;

// From the start of the first buzz to the end of the last
constexpr auto kLeftDuration = 2 * kShort + kGap;
constexpr auto kRightDuration = 3 * kShort + 2 * kGap;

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

    // Like the navigation handler: the turn in the state, and then the event
    void Navigate(TurnSymbol symbol, MSG::NavigationEvent event)
    {
        state.Set<AS::navigation::turn_symbol>(symbol);
        Send<MSG::navigation_event>({event});
    }

    bool IsVibrating() const
    {
        return duty_cycle > 0;
    }

    uint8_t duty_cycle {0};
    // Number of times the motor has been turned on
    unsigned vibrations {0};
    // The duty cycle each time the motor has been turned on
    std::vector<uint8_t> turn_ons;

    MockPwm motor;
    std::unique_ptr<trompeloeil::expectation> motor_calls {
        NAMED_ALLOW_CALL(motor, SetDutyCycle(_)).LR_SIDE_EFFECT({
            if (_1 > 0 && duty_cycle == 0)
            {
                vibrations++;
                turn_ons.push_back(_1);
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

TEST_CASE_FIXTURE(Fixture, "the watch vibrates when the phone looks for it")
{
    Send<MSG::find_device>({true});
    CHECK(IsVibrating());

    AdvanceTimeAndRunLoop(VibratorHandler::kFindOn - 1ms);
    CHECK(IsVibrating());
    AdvanceTimeAndRunLoop(1ms);
    CHECK_FALSE(IsVibrating());

    AdvanceTimeAndRunLoop(VibratorHandler::kFindOff);
    CHECK(IsVibrating());

    WHEN("it isn't stopped")
    {
        AdvanceTimeAndRunLoop(10s);

        THEN("it ends by itself, after three buzzes")
        {
            CHECK_FALSE(IsVibrating());
            CHECK(turn_ons == Strengths {kHigh, kHigh, kHigh});
        }

        AND_WHEN("the phone looks for it again")
        {
            Send<MSG::find_device>({true});

            THEN("it vibrates again")
            {
                CHECK(IsVibrating());
            }
        }
    }

    WHEN("it's stopped on the phone")
    {
        Send<MSG::find_device>({false});

        THEN("the vibration stops")
        {
            CHECK_FALSE(IsVibrating());

            AdvanceTimeAndRunLoop(5s);
            CHECK(vibrations == 2);
        }
    }

    WHEN("a message is received")
    {
        Send<MSG::message>();
        AdvanceTimeAndRunLoop(5s);

        THEN("it vibrates after the search")
        {
            CHECK_FALSE(IsVibrating());
            CHECK(vibrations == 4);
        }
    }

    WHEN("there's an incoming call")
    {
        Send<MSG::incoming_call>();

        THEN("the call takes over")
        {
            CHECK(IsVibrating());
            AdvanceTimeAndRunLoop(VibratorHandler::kCallOn);
            CHECK_FALSE(IsVibrating());
        }

        AND_WHEN("the call ends")
        {
            Send<MSG::call_ended>();
            const auto count = vibrations;
            AdvanceTimeAndRunLoop(5s);

            THEN("the search isn't resumed")
            {
                CHECK_FALSE(IsVibrating());
                CHECK(vibrations == count);
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "stopping a search which isn't ongoing does nothing")
{
    Send<MSG::find_device>({false});
    AdvanceTimeAndRunLoop(5s);

    CHECK(vibrations == 0);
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

TEST_CASE_FIXTURE(Fixture, "left turns give two short buzzes")
{
    WHEN("near the turn")
    {
        Navigate(TurnSymbol::kTurnLeft, Event::kNear);

        THEN("they are medium")
        {
            CHECK(IsVibrating());
            AdvanceTimeAndRunLoop(kLeftDuration);

            CHECK_FALSE(IsVibrating());
            CHECK(turn_ons == Strengths {kMedium, kMedium});
        }
    }

    WHEN("at the turn")
    {
        Navigate(TurnSymbol::kTurnLeft, Event::kAt);

        THEN("they are high")
        {
            AdvanceTimeAndRunLoop(kLeftDuration);

            CHECK_FALSE(IsVibrating());
            CHECK(turn_ons == Strengths {kHigh, kHigh});
        }
    }

    AND_WHEN("nothing more happens")
    {
        Navigate(TurnSymbol::kTurnLeft, Event::kNear);
        AdvanceTimeAndRunLoop(5s);

        THEN("there are no more buzzes")
        {
            CHECK(vibrations == 2);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the buzzes are short with gaps")
{
    Navigate(TurnSymbol::kTurnLeft, Event::kAt);

    AdvanceTimeAndRunLoop(kShort - 1ms);
    CHECK(IsVibrating());
    AdvanceTimeAndRunLoop(1ms);
    CHECK_FALSE(IsVibrating());

    AdvanceTimeAndRunLoop(kGap - 1ms);
    CHECK_FALSE(IsVibrating());
    AdvanceTimeAndRunLoop(1ms);
    CHECK(IsVibrating());
}

TEST_CASE_FIXTURE(Fixture, "right turns give three short buzzes")
{
    Navigate(TurnSymbol::kTurnRight, Event::kAt);
    AdvanceTimeAndRunLoop(kRightDuration);

    CHECK_FALSE(IsVibrating());
    CHECK(turn_ons == Strengths {kHigh, kHigh, kHigh});
}

TEST_CASE_FIXTURE(Fixture, "all kinds of turns are left or right")
{
    // The symbol, and the number of buzzes
    constexpr auto kTurns = std::array {
        std::pair {TurnSymbol::kTurnSharpLeft, 2u},
        std::pair {TurnSymbol::kTurnSlightLeft, 2u},
        std::pair {TurnSymbol::kUturnLeft, 2u},
        std::pair {TurnSymbol::kRampLeft, 2u},
        std::pair {TurnSymbol::kForkLeft, 2u},
        std::pair {TurnSymbol::kRoundaboutLeft, 2u},
        std::pair {TurnSymbol::kTurnSharpRight, 3u},
        std::pair {TurnSymbol::kTurnSlightRight, 3u},
        std::pair {TurnSymbol::kUturnRight, 3u},
        std::pair {TurnSymbol::kRampRight, 3u},
        std::pair {TurnSymbol::kForkRight, 3u},
        std::pair {TurnSymbol::kRoundaboutRight, 3u},
    };

    for (auto [symbol, buzzes] : kTurns)
    {
        CAPTURE(symbol);
        const auto before = vibrations;

        Navigate(symbol, Event::kNear);
        AdvanceTimeAndRunLoop(kRightDuration);

        CHECK(vibrations - before == buzzes);
    }
}

TEST_CASE_FIXTURE(Fixture, "the destination gives one long and one short buzz")
{
    Navigate(TurnSymbol::kDestination, Event::kNear);

    AdvanceTimeAndRunLoop(kLong - 1ms);
    CHECK(IsVibrating());
    AdvanceTimeAndRunLoop(1ms);
    CHECK_FALSE(IsVibrating());

    AdvanceTimeAndRunLoop(kGap);
    CHECK(IsVibrating());
    AdvanceTimeAndRunLoop(kShort);
    CHECK_FALSE(IsVibrating());

    CHECK(turn_ons == Strengths {kMedium, kMedium});
}

TEST_CASE_FIXTURE(Fixture, "other turns, and far away, don't vibrate")
{
    SUBCASE("straight")
    {
        Navigate(TurnSymbol::kStraight, Event::kAt);
    }
    SUBCASE("roundabout straight")
    {
        Navigate(TurnSymbol::kRoundaboutStraight, Event::kAt);
    }
    SUBCASE("merge")
    {
        Navigate(TurnSymbol::kMerge, Event::kAt);
    }
    SUBCASE("off route")
    {
        Navigate(TurnSymbol::kNone, Event::kAt);
    }
    SUBCASE("far from a turn")
    {
        Navigate(TurnSymbol::kTurnLeft, Event::kFar);
    }

    AdvanceTimeAndRunLoop(5s);

    CHECK(vibrations == 0);

    AND_WHEN("a message is received")
    {
        Send<MSG::message>();

        THEN("it vibrates as usual")
        {
            CHECK(vibrations == 1);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "turns don't vibrate when disabled in the configuration")
{
    state.Set<AS::configuration::navigation_buzz>(false);

    Navigate(TurnSymbol::kTurnLeft, Event::kNear);
    Navigate(TurnSymbol::kTurnRight, Event::kAt);
    AdvanceTimeAndRunLoop(5s);

    CHECK(vibrations == 0);

    AND_WHEN("it's enabled again")
    {
        state.Set<AS::configuration::navigation_buzz>(true);
        Navigate(TurnSymbol::kTurnLeft, Event::kAt);

        THEN("turns vibrate again")
        {
            AdvanceTimeAndRunLoop(kLeftDuration);
            CHECK(turn_ons == Strengths {kHigh, kHigh});
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a message during a turn pattern waits until it has ended")
{
    Navigate(TurnSymbol::kTurnRight, Event::kNear);
    AdvanceTimeAndRunLoop(kShort / 2);

    Send<MSG::message>();

    // Would have cut the pattern short
    AdvanceTimeAndRunLoop(kRightDuration - kShort / 2 - 1ms);
    CHECK(turn_ons == Strengths {kMedium, kMedium, kMedium});

    AdvanceTimeAndRunLoop(1ms);
    THEN("the message vibrates after the pattern")
    {
        CHECK(turn_ons == Strengths {kMedium, kMedium, kMedium, kHigh});
        AdvanceTimeAndRunLoop(VibratorHandler::kMessageOn);
        CHECK_FALSE(IsVibrating());
    }
}

TEST_CASE_FIXTURE(Fixture, "turns during a pattern are buzzed after it, the latest one")
{
    Navigate(TurnSymbol::kTurnLeft, Event::kNear);
    AdvanceTimeAndRunLoop(kShort / 2);

    WHEN("a new turn comes, which is then reached")
    {
        Navigate(TurnSymbol::kTurnRight, Event::kNear);
        Navigate(TurnSymbol::kTurnRight, Event::kAt);
        AdvanceTimeAndRunLoop(kLeftDuration + kRightDuration);

        THEN("only the latest is buzzed")
        {
            CHECK(turn_ons == Strengths {kMedium, kMedium, kHigh, kHigh, kHigh});
        }
    }

    WHEN("a new turn comes, and then it's far from it")
    {
        Navigate(TurnSymbol::kTurnRight, Event::kNear);
        Navigate(TurnSymbol::kStraight, Event::kFar);
        AdvanceTimeAndRunLoop(kLeftDuration + kRightDuration);

        THEN("it's not buzzed, since it's stale")
        {
            CHECK(turn_ons == Strengths {kMedium, kMedium});
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "turns during an incoming call are dropped")
{
    Send<MSG::incoming_call>();
    Navigate(TurnSymbol::kTurnLeft, Event::kAt);

    Send<MSG::call_ended>();
    auto count = vibrations;
    AdvanceTimeAndRunLoop(5s);

    CHECK(vibrations == count);
}

TEST_CASE_FIXTURE(Fixture, "a pending turn is dropped by an incoming call")
{
    // The right turn is pending while the left pattern runs, and the call waits for it too
    Navigate(TurnSymbol::kTurnLeft, Event::kNear);
    Navigate(TurnSymbol::kTurnRight, Event::kAt);
    Send<MSG::incoming_call>();

    // The left pattern ends, and the call starts
    AdvanceTimeAndRunLoop(kLeftDuration);
    REQUIRE(turn_ons.size() == 3);
    CHECK(turn_ons.back() == kHigh);

    Send<MSG::call_ended>();
    auto count = vibrations;
    AdvanceTimeAndRunLoop(5s);

    THEN("the right turn isn't buzzed after the call")
    {
        CHECK(vibrations == count);
    }
}

TEST_SUITE_END();
