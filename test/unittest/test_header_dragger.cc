#include "header_dragger.hh"
#include "i_display_properties.hh"
#include "test.hh"

namespace
{

using EventType = hal::IInput::EventType;
using State = HeaderDragger::State;

constexpr auto kHeight = 41;
constexpr auto kStartX = hal::GetDisplayExtents().width - 10;
constexpr auto kDismiss = HeaderDragger::kDismissOffset;

class Fixture
{
public:
    std::optional<HeaderDragger::Drag> Feed(EventType type, int x, int y = 10)
    {
        return dragger.OnInput(
            {.type = type, .x = static_cast<uint16_t>(x), .y = static_cast<uint16_t>(y)}, kHeight);
    }

    // Grab the header, and drag it to the left
    void DragTo(int offset)
    {
        REQUIRE(Feed(EventType::kTouchDown, kStartX));
        REQUIRE(Feed(EventType::kTouchMove, kStartX - offset));
    }

    HeaderDragger dragger;
};

} // namespace

TEST_SUITE_BEGIN("header_dragger");

TEST_CASE_FIXTURE(Fixture, "only the header can be grabbed")
{
    WHEN("it's touched below the header")
    {
        const auto down = Feed(EventType::kTouchDown, kStartX, kHeight);

        THEN("the touch is for the rest of the screen, also if moved into the header")
        {
            CHECK_FALSE(down);
            CHECK_FALSE(dragger.IsDragging());
            CHECK_FALSE(Feed(EventType::kTouchMove, 20, 5));
            CHECK_FALSE(Feed(EventType::kTouchUp, 20, 5));
        }
    }

    WHEN("it's touched at the last row of the header")
    {
        const auto down = Feed(EventType::kTouchDown, kStartX, kHeight - 1);

        THEN("a drag is started, without moving the header")
        {
            REQUIRE(down);
            CHECK(down->state == State::kDragging);
            CHECK(down->offset == 0);
            CHECK(dragger.IsDragging());
        }
        AND_THEN("it continues outside of the header")
        {
            CHECK(Feed(EventType::kTouchMove, kStartX - 30, 100)->offset == 30);
        }
    }

    WHEN("the touch down was never seen")
    {
        THEN("the rest of the touch isn't a drag")
        {
            CHECK_FALSE(Feed(EventType::kTouchMove, 20));
            CHECK_FALSE(Feed(EventType::kTouchUp, 20));
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the header follows the finger to the left")
{
    DragTo(50);

    CHECK(Feed(EventType::kTouchMove, kStartX - 20)->offset == 20);
    // Not to the right
    CHECK(Feed(EventType::kTouchMove, kStartX + 5)->offset == 0);
    CHECK(Feed(EventType::kTouchMove, 0)->offset == kStartX);
}

TEST_CASE_FIXTURE(Fixture, "where the header is released decides where it goes")
{
    DragTo(30);

    WHEN("it's released before the limit")
    {
        const auto up = Feed(EventType::kTouchUp, kStartX - kDismiss + 1);

        THEN("it goes back")
        {
            REQUIRE(up);
            CHECK(up->state == State::kReleasedBack);
            CHECK(up->offset == kDismiss - 1);
            CHECK_FALSE(dragger.IsDragging());
        }
    }

    WHEN("it's released at the limit")
    {
        const auto up = Feed(EventType::kTouchUp, kStartX - kDismiss);

        THEN("it goes out")
        {
            REQUIRE(up);
            CHECK(up->state == State::kReleasedOut);
            CHECK(up->offset == kDismiss);
            CHECK_FALSE(dragger.IsDragging());
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a lost touch up releases the header at the next touch")
{
    // Both on and below the header
    for (auto y : {5, 100})
    {
        CAPTURE(y);
        DragTo(kDismiss + 10);

        const auto down = Feed(EventType::kTouchDown, kStartX, y);

        REQUIRE(down);
        CHECK(down->state == State::kReleasedOut);
        CHECK(down->offset == kDismiss + 10);

        // The rest of the touch is ignored
        CHECK_FALSE(Feed(EventType::kTouchMove, 60));
        CHECK_FALSE(Feed(EventType::kTouchUp, 60));
    }
}

TEST_CASE_FIXTURE(Fixture, "the rest of a cancelled drag is ignored")
{
    DragTo(30);
    dragger.Cancel();

    CHECK_FALSE(dragger.IsDragging());
    CHECK_FALSE(Feed(EventType::kTouchMove, 0));
    CHECK_FALSE(Feed(EventType::kTouchUp, 0));

    // But it can be dragged again
    CHECK(Feed(EventType::kTouchDown, kStartX)->offset == 0);
}

TEST_SUITE_END();
