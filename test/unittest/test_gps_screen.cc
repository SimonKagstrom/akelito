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

namespace
{

using EventType = hal::IInput::EventType;

constexpr int kWidth = hal::GetDisplayExtents().width;
constexpr int kHeight = hal::GetDisplayExtents().height;
constexpr auto kButtonY = kHeight - 30;
constexpr auto kLeft = 30;
constexpr auto kCenter = kWidth / 2;
constexpr auto kRight = kWidth - 30;

// On the buttons, below the icons
constexpr auto kButtonColorY = kHeight - 10;

constexpr uint16_t kBackground = 0;

constexpr auto kSearching = "Searching";

// Keeps the row that has the button colors
class ButtonRowDisplay final : public hal::IRowDisplay
{
public:
    void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) final
    {
        if (y <= kButtonColorY && kButtonColorY < y + height)
        {
            std::copy_n(rgb565 + (kButtonColorY - y) * kWidth, kWidth, row.begin());
        }
    }

    std::array<uint16_t, kWidth> row {};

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

        display = ui::CreateRowDisplay(row_display, buffer, kWidth, kHeight);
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

    void Touch(EventType type, int x, int y = kButtonY)
    {
        screen->HandleInput(
            {.type = type, .x = static_cast<uint16_t>(x), .y = static_cast<uint16_t>(y)});
        Update();
    }

    void Tap(int x, int y = kButtonY)
    {
        Touch(EventType::kTouchDown, x, y);
        Touch(EventType::kTouchUp, x, y);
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

    WorkoutState Workout()
    {
        return state.Get<AS::workout::state>();
    }

    ButtonRowDisplay row_display;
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

    // Outside the button
    Tap(kCenter, 50);
    Tap(kLeft);
    Tap(kRight);
    CHECK_FALSE(GpsEnabled());

    Tap(kCenter);
    CHECK(GpsEnabled());
    CHECK(Workout() == WorkoutState::kOff);

    SetStatus(GpsStatus::kNoFix);
    Tap(kCenter);
    CHECK_FALSE(GpsEnabled());
    CHECK(Workout() == WorkoutState::kOff);
}

TEST_CASE_FIXTURE(Fixture, "the GPS status is shown until there's a fix")
{
    CHECK(Shows("GPS off"));

    Tap(kCenter);
    CHECK(Shows(kSearching));
    CHECK_FALSE(Shows("GPS off"));
    // Silent until the GPS sends something
    CHECK(Shows(icons_font_symbols::kWrongLocation));
    SetStatus(GpsStatus::kNoFix);
    CHECK(Shows(kSearching));
    CHECK(Shows(icons_font_symbols::kNotListedLocation));
    CHECK_FALSE(Shows(icons_font_symbols::kWrongLocation));

    SetStatus(GpsStatus::kSilent);
    CHECK(Shows(icons_font_symbols::kWrongLocation));
    SetStatus(GpsStatus::kNoFix);

    SetStatus(GpsStatus::kPositionValid);
    CHECK_FALSE(Shows(kSearching));

    SetStatus(GpsStatus::kNoFix);
    CHECK(Shows(kSearching));

    WHEN("the fix is lost during a workout")
    {
        state.Set<AS::workout::state>(WorkoutState::kRunning);
        Update();

        THEN("the workout is shown instead")
        {
            CHECK_FALSE(Shows(kSearching));
        }
    }

    WHEN("it's turned off again")
    {
        Tap(kCenter);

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
    Touch(EventType::kTouchDown, kCenter);
    Touch(EventType::kTouchUp, kCenter, 50);
    CHECK_FALSE(GpsEnabled());

    Touch(EventType::kTouchDown, kCenter, 50);
    Touch(EventType::kTouchUp, kCenter);
    CHECK_FALSE(GpsEnabled());
}

TEST_CASE_FIXTURE(Fixture, "a workout is started, paused and stopped")
{
    Tap(kCenter);

    WHEN("the fix arrives during a touch")
    {
        Touch(EventType::kTouchDown, kCenter);
        SetStatus(GpsStatus::kPositionValid);
        Touch(EventType::kTouchUp, kCenter);

        THEN("the button, which has changed, isn't pressed")
        {
            CHECK(GpsEnabled());
            CHECK(Workout() == WorkoutState::kOff);
        }
    }

    WHEN("it's started")
    {
        SetStatus(GpsStatus::kPositionValid);
        Tap(kCenter);
        REQUIRE(Workout() == WorkoutState::kRunning);

        THEN("it can't be stopped without a pause")
        {
            Tap(kRight);
            CHECK(Workout() == WorkoutState::kRunning);
        }

        AND_WHEN("the fix is lost")
        {
            SetStatus(GpsStatus::kNoFix);

            THEN("it can still be paused")
            {
                Tap(kCenter);
                CHECK(Workout() == WorkoutState::kPaused);
            }
        }

        AND_WHEN("the pause button is double-tapped")
        {
            Tap(kCenter);
            Tap(kCenter);

            THEN("it's only paused")
            {
                CHECK(Workout() == WorkoutState::kPaused);
            }

            AND_THEN("it can be resumed")
            {
                Tap(kLeft);
                CHECK(Workout() == WorkoutState::kRunning);
            }

            AND_THEN("it can be stopped, which turns off the GPS")
            {
                Tap(kRight);
                CHECK(Workout() == WorkoutState::kOff);
                CHECK_FALSE(GpsEnabled());
            }

            AND_THEN("it's still paused when the screen is recreated")
            {
                CreateScreen();
                Tap(kRight);
                CHECK(Workout() == WorkoutState::kOff);
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "all buttons have the same color while the screen is locked")
{
    const auto& row = row_display.row;

    state.Set<AS::workout::state>(WorkoutState::kPaused);
    state.Set<AS::screen_locked>(true);
    Update();
    const auto locked_color = row[kLeft];
    CHECK(locked_color != kBackground);
    CHECK(row[kRight] == locked_color);

    state.Set<AS::screen_locked>(false);
    Update();
    CHECK(row[kLeft] != locked_color);
    CHECK(row[kRight] != locked_color);
    CHECK(row[kLeft] != row[kRight]);

    state.Set<AS::screen_locked>(true);
    Update();
    CHECK(row[kLeft] == locked_color);
    CHECK(row[kRight] == locked_color);
}

TEST_SUITE_END();
