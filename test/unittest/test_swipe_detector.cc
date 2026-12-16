#include "swipe_detector.hh"
#include "test.hh"

namespace
{

using Direction = SwipeDetector::Direction;
using EventType = hal::IInput::EventType;

constexpr auto kMinDistance = SwipeDetector::kMinDistance;

class Fixture
{
public:
    // Touch down at (100, 100), and up at a distance from there
    std::optional<Direction> Swipe(int dx, int dy)
    {
        CHECK(Feed(EventType::kTouchDown, 100, 100) == std::nullopt);
        CHECK(Feed(EventType::kTouchMove, 100 + dx / 2, 100 + dy / 2) == std::nullopt);

        return Feed(EventType::kTouchUp, 100 + dx, 100 + dy);
    }

    std::optional<Direction> Feed(EventType type, int x, int y)
    {
        return detector.OnInput(
            {.type = type, .x = static_cast<uint16_t>(x), .y = static_cast<uint16_t>(y)});
    }

    SwipeDetector detector;
};

} // namespace

TEST_SUITE_BEGIN("swipe_detector");

TEST_CASE_FIXTURE(Fixture, "swipes are detected in all directions")
{
    CHECK(Swipe(-60, 0) == Direction::kLeft);
    CHECK(Swipe(60, 0) == Direction::kRight);
    CHECK(Swipe(0, -60) == Direction::kUp);
    CHECK(Swipe(0, 60) == Direction::kDown);
}

TEST_CASE_FIXTURE(Fixture, "the direction is that of the longest distance")
{
    CHECK(Swipe(-60, 50) == Direction::kLeft);
    CHECK(Swipe(50, 60) == Direction::kDown);

    // Horizontal if the same
    CHECK(Swipe(60, 60) == Direction::kRight);
}

TEST_CASE_FIXTURE(Fixture, "short movements are not swipes")
{
    CHECK(Swipe(0, 0) == std::nullopt);
    CHECK(Swipe(kMinDistance - 1, 0) == std::nullopt);
    CHECK(Swipe(0, -(kMinDistance - 1)) == std::nullopt);

    CHECK(Swipe(kMinDistance, 0) == Direction::kRight);
    CHECK(Swipe(0, -kMinDistance) == Direction::kUp);
}

TEST_CASE_FIXTURE(Fixture, "a swipe without a touch down is ignored")
{
    CHECK(Feed(EventType::kTouchMove, 100, 100) == std::nullopt);
    CHECK(Feed(EventType::kTouchUp, 100, 10) == std::nullopt);

    WHEN("a full swipe follows")
    {
        THEN("it's detected")
        {
            CHECK(Swipe(0, 60) == Direction::kDown);

            AND_THEN("another touch up is ignored")
            {
                CHECK(Feed(EventType::kTouchUp, 10, 100) == std::nullopt);
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "button presses don't disturb a swipe")
{
    Feed(EventType::kTouchDown, 100, 100);
    CHECK(Feed(EventType::kButtonDown, 0, 0) == std::nullopt);
    CHECK(Feed(EventType::kButtonUp, 0, 0) == std::nullopt);

    CHECK(Feed(EventType::kTouchUp, 100, 160) == Direction::kDown);
}

TEST_CASE_FIXTURE(Fixture, "a new touch down restarts the swipe, if the touch up was lost")
{
    Feed(EventType::kTouchDown, 100, 10);
    Feed(EventType::kTouchDown, 100, 100);

    CHECK(Feed(EventType::kTouchUp, 100, 110) == std::nullopt);
}

TEST_SUITE_END();
