#include "i_display_properties.hh"
#include "icons_font_symbols.hh"
#include "mock_time.hh"
#include "screen_labels.hh"
#include "screens/gps_screen.hh"
#include "test.hh"
#include "ui_display.hh"

#include <algorithm>
#include <array>
#include <string_view>

using namespace icons_font_symbols;

namespace
{

using EventType = hal::IInput::EventType;

constexpr int kWidth = hal::GetDisplayExtents().width;
constexpr int kHeight = hal::GetDisplayExtents().height;

struct Point
{
    int x;
    int y;
};

// Where the clock is, not on any button
constexpr auto kOutside = Point {kWidth / 2, 10};

// As in the screen
constexpr auto kMainActionChangeGuard = 1s;

// In RGB565
constexpr uint16_t kBackground = 0;
constexpr uint16_t kWhite = 0xffff;
constexpr uint16_t kRed = 0xf800;

constexpr auto kSearching = "Searching";

// Keeps the whole frame, for the button colors
class FrameDisplay final : public hal::IRowDisplay
{
public:
    void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) final
    {
        std::copy_n(rgb565, height * kWidth, frame.begin() + y * kWidth);
    }

    std::array<uint16_t, kWidth * kHeight> frame {};

    void WriteRgb111Rows(uint16_t, uint16_t, const uint8_t*) final
    {
    }

    void ShiftRows(uint16_t, uint16_t, int16_t) final
    {
    }

    void Flip() final
    {
    }

private:
    void SetActive(bool) final
    {
    }
};

class NoNavigator final : public IScreenNavigator
{
public:
    void Push(IScreen&) final
    {
    }

    void Pop() final
    {
    }
};

class Fixture : public TimeFixture
{
public:
    Fixture()
    {
        if (!lv_is_initialized())
        {
            lv_init();
        }

        display = ui::CreateRowDisplay(frame_display, buffer, kWidth, kHeight);
        CreateScreen();
    }

    ~Fixture()
    {
        lv_screen_load(ui::CreateScreen(display));
        screen = nullptr;
        lv_display_delete(display);
    }

    // Replaces the old one, like when switching home screens
    void CreateScreen()
    {
        std::unique_ptr<IScreen> next =
            std::make_unique<GpsScreen>(display, navigator, timer_manager, state);

        next->Activate();
        screen = std::move(next);
        Update();
    }

    void Update()
    {
        (void)screen->Update();
        lv_refr_now(display);
    }

    void Touch(EventType type, Point point)
    {
        screen->HandleInput({.type = type,
                             .x = static_cast<uint16_t>(point.x),
                             .y = static_cast<uint16_t>(point.y)});
        Update();
    }

    void Tap(Point point)
    {
        Touch(EventType::kTouchDown, point);
        Touch(EventType::kTouchUp, point);
    }

    // The button with the icon, wherever it is. Deliberately, after it has changed
    void Tap(std::string_view icon)
    {
        AdvanceTime(kMainActionChangeGuard);
        Tap(ButtonCenter(icon));
    }

    // In the font of the label
    int32_t TextWidth(const char* text)
    {
        auto label = FindLabel(lv_display_get_screen_active(display), text);
        REQUIRE(label);

        lv_point_t size;
        lv_text_get_size(&size,
                         text,
                         lv_obj_get_style_text_font(label, LV_PART_MAIN),
                         0,
                         0,
                         LV_COORD_MAX,
                         LV_TEXT_FLAG_NONE);

        return size.x;
    }

    lv_area_t ButtonArea(std::string_view icon)
    {
        auto label = FindLabel(lv_display_get_screen_active(display), icon);
        REQUIRE(label);

        auto button = lv_obj_get_parent(label);
        lv_obj_update_layout(button);

        lv_area_t area;
        lv_obj_get_coords(button, &area);

        return area;
    }

    Point ButtonCenter(std::string_view icon)
    {
        const auto area = ButtonArea(icon);

        return {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
    }

    // Inside the left edge, beside the icon and away from the rounded corners
    uint16_t ButtonColor(std::string_view icon)
    {
        const auto area = ButtonArea(icon);

        return frame_display.frame[((area.y1 + area.y2) / 2) * kWidth + area.x1 + 2];
    }

    // Where the stop button also is, when paused
    int CountTrackPixels(uint16_t color)
    {
        constexpr auto kMargin = 6;
        auto count = 0;

        for (auto y = kHeight - kMargin - TrackBitmap::kHeight; y < kHeight - kMargin; y++)
        {
            const auto row = frame_display.frame.begin() + y * kWidth;

            count += std::count(
                row + kWidth - kMargin - TrackBitmap::kWidth, row + kWidth - kMargin, color);
        }

        return count;
    }

    void SetStatus(GpsStatus status)
    {
        state.Set<AS::gps::status>(status);
        Update();
    }

    void AdvanceAndExpire(milliseconds time)
    {
        AdvanceTime(time);
        next_expiry = timer_manager.Expire();
        Update();
    }

    bool Shows(std::string_view text)
    {
        return ShowsLabel(lv_display_get_screen_active(display), text);
    }

    bool GpsEnabled()
    {
        return state.Get<AS::gps::enabled>();
    }

    WorkoutControl Workout()
    {
        return state.Get<AS::workout::control>();
    }

    FrameDisplay frame_display;
    alignas(LV_DRAW_BUF_ALIGN) std::array<uint16_t, kWidth * 16> buffer {};
    NoNavigator navigator;
    ApplicationState state;
    os::TimerManager timer_manager {m_sem};
    std::optional<milliseconds> next_expiry;
    lv_display_t* display {nullptr};
    std::unique_ptr<IScreen> screen;
};

} // namespace

TEST_SUITE_BEGIN("gps_screen");

TEST_CASE_FIXTURE(Fixture, "the button toggles the GPS until there's a fix")
{
    REQUIRE_FALSE(GpsEnabled());

    Tap(kOutside);
    CHECK_FALSE(GpsEnabled());

    Tap(kLocationOff);
    CHECK(GpsEnabled());
    CHECK(Workout() == WorkoutControl::kOff);

    SetStatus(GpsStatus::kNoFix);
    Tap(kNotListedLocation);
    CHECK_FALSE(GpsEnabled());
    CHECK(Workout() == WorkoutControl::kOff);
}

TEST_CASE_FIXTURE(Fixture, "the GPS status is shown until there's a fix")
{
    CHECK(Shows("GPS off"));

    Tap(kLocationOff);
    CHECK(Shows(kSearching));
    CHECK_FALSE(Shows("GPS off"));
    // Silent until the GPS sends something
    CHECK(Shows(kWrongLocation));
    SetStatus(GpsStatus::kNoFix);
    CHECK(Shows(kSearching));
    CHECK(Shows(kNotListedLocation));
    CHECK_FALSE(Shows(kWrongLocation));

    SetStatus(GpsStatus::kSilent);
    CHECK(Shows(kWrongLocation));
    SetStatus(GpsStatus::kNoFix);

    SetStatus(GpsStatus::kPositionValid);
    CHECK_FALSE(Shows(kSearching));

    SetStatus(GpsStatus::kNoFix);
    CHECK(Shows(kSearching));

    WHEN("the fix is lost during a workout")
    {
        state.Set<AS::workout::control>(WorkoutControl::kRunning);
        Update();

        THEN("the workout is shown instead")
        {
            CHECK_FALSE(Shows(kSearching));
        }
    }

    WHEN("it's turned off again")
    {
        Tap(kNotListedLocation);

        THEN("it's shown as off")
        {
            CHECK(Shows("GPS off"));
            CHECK_FALSE(Shows(kSearching));
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the searching text is animated")
{
    AdvanceAndExpire(0s);
    CHECK_FALSE(next_expiry);

    state.Set<AS::gps::enabled>(true);
    Update();

    for (auto i = 0; i < 2; i++)
    {
        CHECK(Shows("Searching"));
        AdvanceAndExpire(2s);
        CHECK(Shows("Searching."));
        AdvanceAndExpire(2s);
        CHECK(Shows("Searching.."));
        AdvanceAndExpire(2s);
        CHECK(Shows("Searching..."));
        AdvanceAndExpire(2s);
    }
    AdvanceAndExpire(2s);
    CHECK(next_expiry == 2s);

    WHEN("there's a fix")
    {
        SetStatus(GpsStatus::kPositionValid);
        AdvanceAndExpire(2s);

        THEN("the timer is stopped, until the fix is lost")
        {
            CHECK_FALSE(next_expiry);

            SetStatus(GpsStatus::kNoFix);
            CHECK(Shows(kSearching));
            AdvanceAndExpire(2s);
            CHECK(Shows("Searching."));
        }
    }

    WHEN("there's a fix, while the screen isn't updated")
    {
        state.Set<AS::gps::status>(GpsStatus::kPositionValid);
        AdvanceTime(2s);

        THEN("the timer stops by itself")
        {
            CHECK_FALSE(timer_manager.Expire());
        }
    }

    WHEN("another screen is shown on top")
    {
        screen->Deactivate();
        AdvanceTime(2s);
        CHECK_FALSE(timer_manager.Expire());

        THEN("it's restarted when shown again")
        {
            screen->Activate();
            Update();
            CHECK(Shows(kSearching));
            AdvanceAndExpire(2s);
            CHECK(Shows("Searching."));
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a tap must start and end on the button")
{
    const auto button = ButtonCenter(kLocationOff);

    Touch(EventType::kTouchDown, button);
    Touch(EventType::kTouchUp, kOutside);
    CHECK_FALSE(GpsEnabled());

    Touch(EventType::kTouchDown, kOutside);
    Touch(EventType::kTouchUp, button);
    CHECK_FALSE(GpsEnabled());
}

TEST_CASE_FIXTURE(Fixture, "the main button ignores taps for a while after it changed")
{
    const auto button = ButtonCenter(kLocationOff);

    // Not when the screen is shown
    Tap(button);
    REQUIRE(GpsEnabled());

    Tap(button);
    CHECK(GpsEnabled());

    AdvanceTime(kMainActionChangeGuard - 1ms);
    Tap(button);
    CHECK(GpsEnabled());

    AdvanceTime(1ms);
    Tap(button);
    CHECK_FALSE(GpsEnabled());

    WHEN("only the icon changes")
    {
        AdvanceTime(kMainActionChangeGuard);
        Tap(button);
        REQUIRE(GpsEnabled());
        AdvanceTime(kMainActionChangeGuard);
        SetStatus(GpsStatus::kNoFix);

        THEN("it's not ignored")
        {
            Tap(button);
            CHECK_FALSE(GpsEnabled());
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a workout is started, paused and stopped")
{
    Tap(kLocationOff);

    WHEN("the fix arrives during a touch")
    {
        const auto button = ButtonCenter(kWrongLocation);

        Touch(EventType::kTouchDown, button);
        SetStatus(GpsStatus::kPositionValid);
        Touch(EventType::kTouchUp, button);

        THEN("the button, which has changed, isn't pressed")
        {
            CHECK(GpsEnabled());
            CHECK(Workout() == WorkoutControl::kOff);
        }
    }

    WHEN("it's started")
    {
        SetStatus(GpsStatus::kPositionValid);
        Tap(kPlayArrow);
        REQUIRE(Workout() == WorkoutControl::kRunning);

        THEN("it can't be stopped without a pause")
        {
            CHECK_FALSE(Shows(kStop));
        }

        AND_WHEN("the fix is lost")
        {
            SetStatus(GpsStatus::kNoFix);

            THEN("it can still be paused")
            {
                Tap(kPause);
                CHECK(Workout() == WorkoutControl::kPaused);
            }
        }

        AND_WHEN("the pause button is double-tapped")
        {
            const auto pause = ButtonCenter(kPause);

            AdvanceTime(kMainActionChangeGuard);
            Tap(pause);
            Tap(pause);

            THEN("it's only paused")
            {
                CHECK(Workout() == WorkoutControl::kPaused);
            }

            AND_THEN("it can be resumed")
            {
                Tap(kPlayArrow);
                CHECK(Workout() == WorkoutControl::kRunning);
            }

            AND_THEN("it can be stopped, which turns off the GPS")
            {
                Tap(kStop);
                CHECK(Workout() == WorkoutControl::kOff);
                CHECK_FALSE(GpsEnabled());
            }

            AND_THEN("it's still paused when the screen is recreated")
            {
                CreateScreen();
                Tap(kStop);
                CHECK(Workout() == WorkoutControl::kOff);
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the values are shown during a workout")
{
    state.Set<AS::gps::enabled>(true);
    state.Set<AS::workout::steps>(12345);
    state.Set<AS::workout::time>(60 * 60 + 5 * 60 + 23);
    state.Set<AS::workout::pace>(5 * 60 + 9);

    WHEN("there's no workout")
    {
        Update();

        THEN("they are hidden")
        {
            CHECK_FALSE(Shows("12345"));
            CHECK_FALSE(Shows("1:05:23"));
        }
    }

    for (auto control : {WorkoutControl::kRunning, WorkoutControl::kPaused})
    {
        CAPTURE(control);
        state.Set<AS::workout::control>(control);
        Update();

        CHECK(Shows("1:05:23"));
        CHECK(Shows("5:09"));
        CHECK(Shows("12345"));
        CHECK(Shows("steps"));

        // Beside each other, with a gap. The display is much wider here than on the watch
        constexpr auto kWatchWidth = 176 - 2 * 6;
        constexpr auto kMinimumGap = 10;
        CHECK(TextWidth("1:05:23") + kMinimumGap + TextWidth("12345") <= kWatchWidth);
    }
}

TEST_CASE_FIXTURE(Fixture, "the track is shown while the workout is running")
{
    constexpr auto kDotPixels = 5 * 5;

    // From an earlier workout. As the workout handler, the generation is set after the change
    state.LockWritable<AS::workout::track>()->MoveTo({0, 0});
    auto generation =
        state.LockWritable<AS::workout::track>()->LineTo({20 * TrackBitmap::kMetersPerPixel, 0});
    state.Set<AS::workout::track_generation>(generation);
    SetStatus(GpsStatus::kPositionValid);
    CHECK(CountTrackPixels(kBackground) == TrackBitmap::kWidth * TrackBitmap::kHeight);

    state.Set<AS::workout::control>(WorkoutControl::kRunning);
    Update();
    // The rest is below the dot
    CHECK(CountTrackPixels(kWhite) == 18);
    CHECK(CountTrackPixels(kRed) == kDotPixels);

    WHEN("it changes")
    {
        generation = state.LockWritable<AS::workout::track>()->LineTo(
            {20 * TrackBitmap::kMetersPerPixel, 10 * TrackBitmap::kMetersPerPixel});
        state.Set<AS::workout::track_generation>(generation);
        Update();

        THEN("it's redrawn")
        {
            CHECK(CountTrackPixels(kWhite) == 28);
            CHECK(CountTrackPixels(kRed) == kDotPixels);
        }
    }

    WHEN("the current position is in a corner of the picture")
    {
        constexpr auto kLeft = -TrackBitmap::kWidth / 2;
        constexpr auto kRight = TrackBitmap::kWidth / 2 - 1;
        constexpr auto kTop = TrackBitmap::kHeight / 2;
        constexpr auto kBottom = -TrackBitmap::kHeight / 2 + 1;

        for (const auto& [east, north] : {std::pair {kLeft, kTop},
                                          std::pair {kRight, kTop},
                                          std::pair {kRight, kBottom},
                                          std::pair {kLeft, kBottom}})
        {
            CAPTURE(east);
            CAPTURE(north);
            generation = state.LockWritable<AS::workout::track>()->LineTo(
                {east * TrackBitmap::kMetersPerPixel, north * TrackBitmap::kMetersPerPixel});
            state.Set<AS::workout::track_generation>(generation);
            Update();

            // THEN the whole dot is shown, partly outside of the picture
            CHECK(CountTrackPixels(kRed) == 3 * 3);
            CHECK(std::ranges::count(frame_display.frame, kRed) == kDotPixels);
        }
    }

    WHEN("it's cleared")
    {
        generation = state.LockWritable<AS::workout::track>()->Clear();
        state.Set<AS::workout::track_generation>(generation);
        Update();

        THEN("nothing is shown")
        {
            CHECK(CountTrackPixels(kBackground) == TrackBitmap::kWidth * TrackBitmap::kHeight);
        }
    }

    WHEN("the workout is paused")
    {
        state.Set<AS::workout::control>(WorkoutControl::kPaused);
        Update();

        THEN("the stop button is shown instead")
        {
            CHECK(Shows(kStop));
            generation = state.LockWritable<AS::workout::track>()->Clear();
            state.Set<AS::workout::track_generation>(generation);
            const auto frame = frame_display.frame;
            Update();
            CHECK(frame == frame_display.frame);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "all buttons have the same color while the screen is locked")
{
    state.Set<AS::workout::control>(WorkoutControl::kPaused);
    state.Set<AS::screen_locked>(true);
    Update();
    const auto locked_color = ButtonColor(kPlayArrow);
    CHECK(locked_color != kBackground);
    CHECK(ButtonColor(kStop) == locked_color);

    state.Set<AS::screen_locked>(false);
    Update();
    CHECK(ButtonColor(kPlayArrow) != locked_color);
    CHECK(ButtonColor(kStop) != locked_color);
    CHECK(ButtonColor(kPlayArrow) != ButtonColor(kStop));

    state.Set<AS::screen_locked>(true);
    Update();
    CHECK(ButtonColor(kPlayArrow) == locked_color);
    CHECK(ButtonColor(kStop) == locked_color);
}

TEST_SUITE_END();
