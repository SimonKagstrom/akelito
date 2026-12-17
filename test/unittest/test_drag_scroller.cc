#include "drag_scroller.hh"
#include "test.hh"

namespace
{

using EventType = hal::IInput::EventType;

constexpr auto kMax = 100;

class Fixture
{
public:
    std::optional<int> Feed(EventType type, int x, int y)
    {
        return scroller.OnInput(
            {.type = type, .x = static_cast<uint16_t>(x), .y = static_cast<uint16_t>(y)},
            scroll,
            kMax);
    }

    DragScroller scroller;
    int scroll {20};
};

} // namespace

TEST_SUITE_BEGIN("drag_scroller");

TEST_CASE_FIXTURE(Fixture, "dragging up scrolls forward, following the finger")
{
    CHECK_FALSE(Feed(EventType::kTouchDown, 80, 100));

    GIVEN("a move shorter than the start distance")
    {
        THEN("it's not a drag")
        {
            CHECK_FALSE(Feed(EventType::kTouchMove, 80, 100 - DragScroller::kStartDistance + 1));
        }
    }

    WHEN("dragged up")
    {
        THEN("the scroll follows the finger from where it was on touch down")
        {
            scroll = 50; // Ignored after touch down
            CHECK(Feed(EventType::kTouchMove, 80, 90) == 30);
            CHECK(Feed(EventType::kTouchMove, 80, 70) == 50);
            CHECK(Feed(EventType::kTouchUp, 80, 75) == 45);
        }
    }

    WHEN("dragged down")
    {
        THEN("it scrolls backward")
        {
            CHECK(Feed(EventType::kTouchMove, 80, 110) == 10);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the drag scroll stays within the content")
{
    REQUIRE_FALSE(Feed(EventType::kTouchDown, 80, 100));

    CHECK(Feed(EventType::kTouchMove, 80, 150) == 0);
    CHECK(Feed(EventType::kTouchMove, 80, 0) == kMax);

    AND_THEN("content which fits isn't scrolled")
    {
        CHECK(scroller.OnInput({.type = EventType::kTouchMove, .x = 80, .y = 50}, 0, -10) == 0);
    }
}

TEST_CASE_FIXTURE(Fixture, "horizontal drags don't scroll")
{
    REQUIRE_FALSE(Feed(EventType::kTouchDown, 80, 100));

    CHECK_FALSE(Feed(EventType::kTouchMove, 60, 98));
    AND_THEN("it stays ignored, even if it turns vertical")
    {
        CHECK_FALSE(Feed(EventType::kTouchMove, 60, 40));
        CHECK_FALSE(Feed(EventType::kTouchUp, 60, 40));
    }
}

TEST_CASE_FIXTURE(Fixture, "a cancelled drag doesn't scroll")
{
    REQUIRE_FALSE(Feed(EventType::kTouchDown, 80, 100));
    REQUIRE(Feed(EventType::kTouchMove, 80, 80));

    scroller.Cancel();
    CHECK_FALSE(Feed(EventType::kTouchMove, 80, 60));

    AND_THEN("the next touch scrolls again")
    {
        scroll = 0;
        REQUIRE_FALSE(Feed(EventType::kTouchDown, 80, 100));
        CHECK(Feed(EventType::kTouchMove, 80, 90) == 10);
    }
}

TEST_SUITE_END();
