#include "i_display_properties.hh"
#include "screen_dragger.hh"
#include "swipe_detector.hh"
#include "test.hh"

namespace
{

using EventType = hal::IInput::EventType;
using State = ScreenDragger::State;

constexpr auto kSwitch = ScreenDragger::kSwitchOffset;

class Fixture
{
public:
    std::optional<ScreenDragger::Drag> Feed(EventType type, int y)
    {
        return dragger.OnInput({.type = type, .x = 50, .y = static_cast<uint16_t>(y)});
    }

    // Grab the screen at row 10, and drag it
    void DragTo(int offset)
    {
        REQUIRE(Feed(EventType::kTouchDown, 10));
        REQUIRE(Feed(EventType::kTouchMove, 10 + offset));
    }

    ScreenDragger dragger;
};

} // namespace

TEST_SUITE_BEGIN("screen_dragger");

TEST_CASE_FIXTURE(Fixture, "the screen can only be grabbed by the top")
{
    WHEN("it's touched below the top")
    {
        const auto down = Feed(EventType::kTouchDown, ScreenDragger::kGrabHeight);

        THEN("the touch is for the screens")
        {
            CHECK_FALSE(down);
            CHECK_FALSE(dragger.IsDragging());
            CHECK_FALSE(Feed(EventType::kTouchMove, 5));
            CHECK_FALSE(Feed(EventType::kTouchMove, 100));
            CHECK_FALSE(Feed(EventType::kTouchUp, 100));
        }
    }

    WHEN("it's touched at the last row of the top")
    {
        const auto down = Feed(EventType::kTouchDown, ScreenDragger::kGrabHeight - 1);

        THEN("a drag is started, without moving the screen")
        {
            REQUIRE(down);
            CHECK(down->state == State::kDragging);
            CHECK(down->offset == 0);
            CHECK(dragger.IsDragging());
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the screen follows the finger")
{
    REQUIRE(Feed(EventType::kTouchDown, 10));

    WHEN("the finger is moved down and up")
    {
        THEN("the offset is the distance from where it was grabbed")
        {
            CHECK(Feed(EventType::kTouchMove, 60)->offset == 50);
            CHECK(Feed(EventType::kTouchMove, 30)->offset == 20);
            CHECK(Feed(EventType::kTouchMove, 30)->state == State::kDragging);
        }
    }

    WHEN("the finger is moved above where it was grabbed")
    {
        THEN("the screen stays at the top")
        {
            CHECK(Feed(EventType::kTouchMove, 0)->offset == 0);
        }
    }

    WHEN("the finger is moved outside of the display")
    {
        THEN("the screen stops at the bottom")
        {
            constexpr auto kHeight = hal::GetDisplayExtents().height;

            CHECK(Feed(EventType::kTouchMove, kHeight + 100)->offset == kHeight);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "where it's released decides where the screen goes")
{
    DragTo(30);

    WHEN("it's released above the bottom third")
    {
        const auto up = Feed(EventType::kTouchUp, 10 + kSwitch - 1);

        THEN("it goes to the top, from where it was released")
        {
            REQUIRE(up);
            CHECK(up->state == State::kReleasedToTop);
            CHECK(up->offset == kSwitch - 1);
        }
    }

    WHEN("it's released in the bottom third")
    {
        const auto up = Feed(EventType::kTouchUp, 10 + kSwitch);

        THEN("it goes to the bottom, from where it was released")
        {
            REQUIRE(up);
            CHECK(up->state == State::kReleasedToBottom);
            CHECK(up->offset == kSwitch);
        }
        AND_THEN("the drag has ended")
        {
            CHECK_FALSE(dragger.IsDragging());
            CHECK_FALSE(Feed(EventType::kTouchMove, 100));
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "button presses during a drag are for the screens")
{
    DragTo(30);

    CHECK_FALSE(Feed(EventType::kButtonDown, 0));
    CHECK_FALSE(Feed(EventType::kButtonUp, 0));

    CHECK(dragger.IsDragging());
    CHECK(Feed(EventType::kTouchMove, 60)->offset == 50);
}

TEST_CASE_FIXTURE(Fixture, "a lost touch up releases the screen at the next touch")
{
    // Both on and below the top
    for (auto y : {5, 100})
    {
        CAPTURE(y);
        DragTo(kSwitch + 10);

        const auto down = Feed(EventType::kTouchDown, y);

        // Released where it was
        REQUIRE(down);
        CHECK(down->state == State::kReleasedToBottom);
        CHECK(down->offset == kSwitch + 10);
        CHECK_FALSE(dragger.IsDragging());

        // The rest of the touch is ignored
        CHECK_FALSE(Feed(EventType::kTouchMove, 60));
        CHECK_FALSE(Feed(EventType::kTouchUp, 60));
    }
}

TEST_CASE_FIXTURE(Fixture, "a cancelled drag doesn't affect what's shown instead")
{
    SwipeDetector swipe_detector;

    DragTo(30);

    WHEN("the drag is cancelled, e.g., by a message")
    {
        dragger.Cancel();

        THEN("it's stopped")
        {
            CHECK_FALSE(dragger.IsDragging());
        }
        AND_THEN("the rest of the touch is neither a drag nor a swipe")
        {
            for (auto type : {EventType::kTouchMove, EventType::kTouchUp})
            {
                CHECK_FALSE(Feed(type, 150));
                CHECK_FALSE(swipe_detector.OnInput({.type = type, .x = 50, .y = 150}));
            }
        }
        AND_THEN("the screen can be dragged again, from the top")
        {
            Feed(EventType::kTouchUp, 150);

            const auto down = Feed(EventType::kTouchDown, 10);
            REQUIRE(down);
            CHECK(down->state == State::kDragging);
            CHECK(down->offset == 0);
        }
    }
}

TEST_SUITE_END();
