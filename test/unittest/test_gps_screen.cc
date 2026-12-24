#include "i_display_properties.hh"
#include "mock_time.hh"
#include "screens/gps_screen.hh"
#include "test.hh"
#include "ui_display.hh"

#include <algorithm>
#include <array>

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
        std::unique_ptr<IScreen> next = std::make_unique<GpsScreen>(display, navigator, state);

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
