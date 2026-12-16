#include "test.hh"
#include "touch_tracker.hh"

using EventType = hal::IInput::EventType;
using Phase = TouchTracker::Phase;

TEST_SUITE_BEGIN("touch_tracker");

TEST_CASE("a touch is followed from down to up")
{
    TouchTracker tracker;

    WHEN("the finger is put down")
    {
        const auto down = tracker.OnInput({.type = EventType::kTouchDown, .x = 50, .y = 60});

        THEN("the touch starts there")
        {
            REQUIRE(down);
            CHECK(down->phase == Phase::kDown);
            CHECK(down->start_x == 50);
            CHECK(down->start_y == 60);
            CHECK(down->dx == 0);
            CHECK(down->dy == 0);
        }

        AND_WHEN("it's moved")
        {
            const auto move = tracker.OnInput({.type = EventType::kTouchMove, .x = 40, .y = 75});

            THEN("the distance is from the start")
            {
                REQUIRE(move);
                CHECK(move->phase == Phase::kMove);
                CHECK(move->start_x == 50);
                CHECK(move->start_y == 60);
                CHECK(move->dx == -10);
                CHECK(move->dy == 15);
            }
        }

        AND_WHEN("a button is pressed")
        {
            THEN("it isn't part of the touch")
            {
                CHECK_FALSE(tracker.OnInput({.type = EventType::kButtonDown, .x = 0, .y = 0}));
            }
        }

        AND_WHEN("it's lifted")
        {
            const auto up = tracker.OnInput({.type = EventType::kTouchUp, .x = 50, .y = 160});

            THEN("the touch ends")
            {
                REQUIRE(up);
                CHECK(up->phase == Phase::kUp);
                CHECK(up->dy == 100);

                CHECK_FALSE(tracker.OnInput({.type = EventType::kTouchMove, .x = 1, .y = 1}));
                CHECK_FALSE(tracker.OnInput({.type = EventType::kTouchUp, .x = 1, .y = 1}));
            }
        }

        AND_WHEN("the touch is cancelled")
        {
            tracker.Cancel();

            THEN("the rest of it is ignored")
            {
                CHECK_FALSE(tracker.OnInput({.type = EventType::kTouchMove, .x = 1, .y = 1}));
                CHECK_FALSE(tracker.OnInput({.type = EventType::kTouchUp, .x = 1, .y = 1}));
            }
            AND_THEN("the next one is followed")
            {
                const auto next = tracker.OnInput({.type = EventType::kTouchDown, .x = 1, .y = 2});

                REQUIRE(next);
                CHECK(next->start_x == 1);
                CHECK(next->start_y == 2);
            }
        }
    }
}

TEST_CASE("a touch without a touch down is ignored")
{
    TouchTracker tracker;

    CHECK_FALSE(tracker.OnInput({.type = EventType::kTouchMove, .x = 1, .y = 1}));
    CHECK_FALSE(tracker.OnInput({.type = EventType::kTouchUp, .x = 1, .y = 1}));
}

TEST_SUITE_END();
