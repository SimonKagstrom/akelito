#include "i_display_properties.hh"
#include "icons_font_symbols.hh"
#include "mock_time.hh"
#include "screen_labels.hh"
#include "screens/workout_mode_screen.hh"
#include "test.hh"
#include "ui_display.hh"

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

class NoDisplay final : public hal::IRowDisplay
{
public:
    void WriteRgb565Rows(uint16_t, uint16_t, const uint16_t*) final
    {
    }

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

class CountingNavigator final : public IScreenNavigator
{
public:
    void Push(IScreen&) final
    {
    }

    void Pop() final
    {
        pop_count++;
    }

    int pop_count {0};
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

        state.Set<AS::screen_locked>(false);
        display = ui::CreateRowDisplay(no_display, buffer, kWidth, kHeight);
        screen = std::make_unique<WorkoutModeScreen>(display, navigator, timer_manager, state);
        screen->Activate();
        Update();
    }

    ~Fixture()
    {
        lv_screen_load(ui::CreateScreen(display));
        screen = nullptr;
        lv_display_delete(display);
    }

    void Update()
    {
        (void)screen->Update();
        lv_refr_now(display);
    }

    void Tap(std::string_view icon)
    {
        auto label = FindLabel(lv_display_get_screen_active(display), icon);
        REQUIRE(label);

        lv_area_t area;
        lv_obj_get_coords(lv_obj_get_parent(label), &area);

        for (auto type : {EventType::kTouchDown, EventType::kTouchUp})
        {
            screen->HandleInput({.type = type,
                                 .x = static_cast<uint16_t>((area.x1 + area.x2) / 2),
                                 .y = static_cast<uint16_t>((area.y1 + area.y2) / 2)});
        }
    }

    void AdvanceAndExpire(milliseconds time)
    {
        AdvanceTime(time);
        timer_manager.Expire();
    }

    WorkoutControl Workout()
    {
        return state.Get<AS::workout::control>();
    }

    NoDisplay no_display;
    alignas(LV_DRAW_BUF_ALIGN) std::array<uint16_t, kWidth * 16> buffer {};
    CountingNavigator navigator;
    ApplicationState state;
    os::TimerManager timer_manager {m_sem};
    lv_display_t* display {nullptr};
    std::unique_ptr<IScreen> screen;
};

} // namespace

TEST_SUITE_BEGIN("workout_mode_screen");

TEST_CASE_FIXTURE(Fixture, "the mode buttons start a workout in that mode")
{
    for (const auto& [icon, mode] : {std::pair {kDirectionsBike, WorkoutMode::kCycling},
                                     std::pair {kRawOn, WorkoutMode::kRaw},
                                     std::pair {kDirectionsRun, WorkoutMode::kRunning}})
    {
        CAPTURE(mode);
        state.Set<AS::workout::control>(WorkoutControl::kOff);
        navigator.pop_count = 0;

        Tap(icon);

        CHECK(state.Get<AS::workout::mode>() == mode);
        CHECK(Workout() == WorkoutControl::kRunning);
        CHECK(navigator.pop_count == 1);
    }
}

TEST_CASE_FIXTURE(Fixture, "the workout can be cancelled")
{
    WHEN("the cancel button is pressed")
    {
        Tap(kClose);

        THEN("the screen is closed, without a workout")
        {
            CHECK(navigator.pop_count == 1);
            CHECK(Workout() == WorkoutControl::kOff);
        }
    }

    WHEN("there's no input for a while")
    {
        AdvanceAndExpire(WorkoutModeScreen::kInactivityTimeout - 1ms);
        CHECK(navigator.pop_count == 0);
        AdvanceAndExpire(1ms);

        THEN("the screen is closed, without a workout")
        {
            CHECK(navigator.pop_count == 1);
            CHECK(Workout() == WorkoutControl::kOff);
        }
    }

    WHEN("it's touched outside of the buttons")
    {
        AdvanceAndExpire(WorkoutModeScreen::kInactivityTimeout - 1ms);
        screen->HandleInput({.type = EventType::kTouchDown, .x = kWidth / 2, .y = 10});
        screen->HandleInput({.type = EventType::kTouchUp, .x = kWidth / 2, .y = 10});
        AdvanceAndExpire(WorkoutModeScreen::kInactivityTimeout - 1ms);

        THEN("it stays open for longer")
        {
            CHECK(navigator.pop_count == 0);
            AdvanceAndExpire(1ms);
            CHECK(navigator.pop_count == 1);
        }
    }

    WHEN("another screen is shown on top")
    {
        screen->Deactivate();
        AdvanceAndExpire(WorkoutModeScreen::kInactivityTimeout);

        THEN("it isn't closed until it's been shown again")
        {
            CHECK(navigator.pop_count == 0);
            screen->Activate();
            AdvanceAndExpire(WorkoutModeScreen::kInactivityTimeout);
            CHECK(navigator.pop_count == 1);
        }
    }
}

TEST_SUITE_END();
