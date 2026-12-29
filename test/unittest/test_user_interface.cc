#include "hal/mock/mock_display_brightness.hh"
#include "hal/mock/mock_ota_updater.hh"
#include "i_display_properties.hh"
#include "icons_font_symbols.hh"
#include "screen_labels.hh"
#include "test.hh"
#include "thread_fixture.hh"
#include "ui_colors.hh"
#include "ui_display.hh"
#include "user_interface.hh"

#include <memory>

namespace
{

using EventType = hal::IInput::EventType;

constexpr uint16_t kHeight = hal::GetDisplayExtents().height;

// From when the screen is locked
constexpr auto kReturnToClockTimeout = 10s;

enum class Shown : uint8_t
{
    kClock,
    kCalendar,
    kGps,
    kMenu,
    kMessage,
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

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        state.Set<AS::screen_locked>(false);
        ui = std::make_unique<UserInterface>(
            no_display, backlight, state, post_office, updater, std::span<const DebugHistogram> {});
        SetThread(ui.get());
        ui->Start("ui");
        RunLoopWhileReady();
    }

    ~Fixture()
    {
        // The UI is never destroyed on the target, so it leaves the displays
        for (auto display = lv_display_get_next(nullptr); display;
             display = lv_display_get_next(display))
        {
            lv_screen_load(ui::CreateScreen(display));
        }
        ui = nullptr;
        while (auto display = lv_display_get_next(nullptr))
        {
            lv_display_delete(display);
        }
        lv_tick_set_cb(nullptr);
    }

    void Touch(EventType type, uint16_t y)
    {
        post_office.Send<MSG::input_event>({{.type = type, .x = 50, .y = y}});
        RunLoopWhileReady();
    }

    // To the next home screen
    void DragDown()
    {
        Touch(EventType::kTouchDown, 5);
        Touch(EventType::kTouchMove, kHeight / 2);
        Touch(EventType::kTouchUp, kHeight - 1);
    }

    void DragTo(Shown screen)
    {
        for (auto i = 0; i < 4 && GetShown() != screen; i++)
        {
            DragDown();
        }
        REQUIRE(GetShown() == screen);
    }

    void SetLocked(bool locked)
    {
        state.Set<AS::screen_locked>(locked);
        RunLoopWhileReady();
    }

    Shown GetShown()
    {
        // The front display, which is created first
        auto screen = lv_display_get_screen_active(lv_display_get_default());

        if (ShowsLabel(screen, "A title"))
        {
            return Shown::kMessage;
        }
        if (ShowsLabel(screen, icons_font_symbols::kSettings))
        {
            return Shown::kMenu;
        }
        if (ShowsLabel(screen, "0 steps"))
        {
            return Shown::kClock;
        }

        return lv_color_eq(lv_obj_get_style_bg_color(screen, LV_PART_MAIN), ui::kWhite)
                   ? Shown::kCalendar
                   : Shown::kGps;
    }

    // The indicator in the top middle, or null if it's hidden
    lv_obj_t* GetTopMiddleDot()
    {
        auto display = lv_display_get_default();
        auto top_layer = lv_display_get_layer_top(display);
        lv_point_t point {.x = lv_display_get_horizontal_resolution(display) / 2, .y = 2};

        lv_obj_update_layout(top_layer);
        for (auto i = 0U; i < lv_obj_get_child_count(top_layer); i++)
        {
            auto child = lv_obj_get_child(top_layer, i);
            lv_area_t area;

            lv_obj_get_coords(child, &area);
            if (!lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) && point.x >= area.x1 &&
                point.x <= area.x2 && point.y >= area.y1 && point.y <= area.y2)
            {
                return child;
            }
        }

        return nullptr;
    }

    NoDisplay no_display;
    MockDisplayBrightness backlight;
    MockOtaUpdater updater;
    ApplicationState state;
    PostOffice<MSG::AllMessages> post_office;
    std::unique_ptr<UserInterface> ui;
};

} // namespace

TEST_SUITE_BEGIN("user_interface");

TEST_CASE_FIXTURE(Fixture, "dragging down goes through the home screens")
{
    CHECK(GetShown() == Shown::kClock);
    DragDown();
    CHECK(GetShown() == Shown::kCalendar);
    DragDown();
    CHECK(GetShown() == Shown::kGps);
    DragDown();
    CHECK(GetShown() == Shown::kMenu);
    DragDown();
    CHECK(GetShown() == Shown::kClock);
}

TEST_CASE_FIXTURE(Fixture, "the calendar and menu return to the clock when locked for a while")
{
    auto screen = Shown::kCalendar;

    SUBCASE("calendar")
    {
        screen = Shown::kCalendar;
    }
    SUBCASE("menu")
    {
        screen = Shown::kMenu;
    }
    DragTo(screen);

    // Not while unlocked
    AdvanceTimeAndRunLoop(kReturnToClockTimeout * 2);
    CHECK(GetShown() == screen);

    SetLocked(true);
    AdvanceTimeAndRunLoop(kReturnToClockTimeout - 1s);
    CHECK(GetShown() == screen);

    WHEN("it stays locked")
    {
        AdvanceTimeAndRunLoop(1s);

        THEN("the clock is shown")
        {
            CHECK(GetShown() == Shown::kClock);
        }
        AND_THEN("the calendar is next after it, as usual")
        {
            SetLocked(false);
            DragDown();
            CHECK(GetShown() == Shown::kCalendar);
        }
    }

    WHEN("it's unlocked before that")
    {
        SetLocked(false);
        AdvanceTimeAndRunLoop(kReturnToClockTimeout * 2);

        THEN("the screen is still shown")
        {
            CHECK(GetShown() == screen);
        }
        AND_THEN("the time starts over on the next lock")
        {
            SetLocked(true);
            AdvanceTimeAndRunLoop(kReturnToClockTimeout - 1s);
            CHECK(GetShown() == screen);
            AdvanceTimeAndRunLoop(1s);
            CHECK(GetShown() == Shown::kClock);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the GPS screen is kept when locked")
{
    DragTo(Shown::kGps);

    SetLocked(true);
    AdvanceTimeAndRunLoop(kReturnToClockTimeout * 2);
    CHECK(GetShown() == Shown::kGps);
}

TEST_CASE_FIXTURE(Fixture, "a message on top of the calendar stays, but the clock is below it")
{
    DragTo(Shown::kCalendar);
    post_office.Send<MSG::message>({.id = 1, .source = "SMS", .title = "A title", .body = "Text"});
    RunLoopWhileReady();
    REQUIRE(GetShown() == Shown::kMessage);

    SetLocked(true);
    AdvanceTimeAndRunLoop(kReturnToClockTimeout * 2);
    CHECK(GetShown() == Shown::kMessage);

    post_office.Send<MSG::dismiss_message>({.id = 1});
    RunLoopWhileReady();
    CHECK(GetShown() == Shown::kClock);
}

TEST_CASE_FIXTURE(Fixture, "a dot is shown until a new application is valid")
{
    CHECK(GetTopMiddleDot() == nullptr);

    state.Set<AS::ota::application_updated>(true);
    RunLoopWhileReady();
    auto dot = GetTopMiddleDot();
    REQUIRE(dot);
    CHECK(lv_color_eq(lv_obj_get_style_bg_color(dot, LV_PART_MAIN), ui::kWhite));

    // On a white background
    DragTo(Shown::kCalendar);
    CHECK(GetTopMiddleDot() == dot);
    CHECK(lv_color_eq(lv_obj_get_style_bg_color(dot, LV_PART_MAIN), ui::kBlack));

    state.Set<AS::ota::application_updated>(false);
    RunLoopWhileReady();
    CHECK(GetTopMiddleDot() == nullptr);
}

TEST_SUITE_END();
