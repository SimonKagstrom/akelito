#include "hal/mock/mock_display_brightness.hh"
#include "hal/mock/mock_ota_updater.hh"
#include "i_display_properties.hh"
#include "icons_font_symbols.hh"
#include "rgb111_frame.hh"
#include "screen_labels.hh"
#include "test.hh"
#include "thread_fixture.hh"
#include "ui_colors.hh"
#include "ui_display.hh"
#include "user_interface.hh"

#include <algorithm>
#include <memory>
#include <numeric>
#include <vector>

namespace
{

using EventType = hal::IInput::EventType;

constexpr uint16_t kWidth = hal::GetDisplayExtents().width;
constexpr uint16_t kHeight = hal::GetDisplayExtents().height;

// From when the screen is locked
constexpr auto kReturnToClockTimeout = 10s;

// At most
constexpr auto kSlideDuration = milliseconds(ScreenSlide::kFullDurationMs);
constexpr uint16_t kReleaseToTop = ScreenDragger::kSwitchOffset - 10;
constexpr uint16_t kReleaseToBottom = ScreenDragger::kSwitchOffset + 10;

enum class Shown : uint8_t
{
    kClock,
    kCalendar,
    kGps,
    kMenu,
    kMessage,
    kUpdate,
};

class FrameDisplay final : public hal::IRowDisplay
{
public:
    void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) final
    {
        m_frame->WriteRgb565Rows(y, height, rgb565);
    }

    void WriteRgb111Rows(uint16_t y, uint16_t height, const uint8_t* rgb111) final
    {
        m_frame->WriteRgb111Rows(y, height, rgb111);
    }

    void ShiftRows(uint16_t y, uint16_t height, int16_t distance) final
    {
        m_frame->ShiftRows(y, height, distance);
        shifts.push_back(distance);
    }

    void Flip() final
    {
    }

    std::vector<uint8_t> GetPixels() const
    {
        std::vector<uint8_t> out;

        for (auto y = 0; y < kHeight; y++)
        {
            const auto row = m_frame->GetRowPixels(y);

            out.insert(out.end(), row.begin(), row.end());
        }

        return out;
    }

    // How the front screen has been moved
    std::vector<int> shifts;

private:
    void SetActive(bool) final
    {
    }

    using Frame = Rgb111Frame<kWidth, kHeight>;

    std::unique_ptr<Frame> m_frame {std::make_unique<Frame>()};
};

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        state.Set<AS::screen_locked>(false);
        ui = std::make_unique<UserInterface>(
            display, backlight, state, post_office, updater, std::span<const DebugHistogram> {});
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

    void Touch(EventType type, uint16_t y, uint16_t x = 50)
    {
        post_office.Send<MSG::input_event>({{.type = type, .x = x, .y = y}});
        RunLoopWhileReady();
    }

    // Drag the screen by its top, and release it at the offset
    void DragAndRelease(uint16_t offset)
    {
        Touch(EventType::kTouchDown, 5);
        Touch(EventType::kTouchMove, 5 + offset);
        display.shifts.clear();
        Touch(EventType::kTouchUp, 5 + offset);
    }

    // To the next home screen
    void DragDown()
    {
        DragAndRelease(kReleaseToBottom);
        AdvanceTimeAndRunLoop(kSlideDuration);
    }

    void DragTo(Shown screen)
    {
        for (auto i = 0; i < 4 && GetShown() != screen; i++)
        {
            DragDown();
        }
        REQUIRE(GetShown() == screen);
    }

    // With the button on the menu screen
    void StartUpdate()
    {
        ALLOW_CALL(updater, GetInstructions()).RETURN("Send it");

        DragTo(Shown::kMenu);
        auto icon = FindLabel(lv_display_get_screen_active(lv_display_get_default()),
                              icons_font_symbols::kSystemUpdateAlt);
        REQUIRE(icon);
        lv_area_t area;
        lv_obj_get_coords(icon, &area);
        Touch(EventType::kTouchDown, area.y1, area.x1);
        Touch(EventType::kTouchUp, area.y1, area.x1);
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
        if (ShowsLabel(screen, "OTA update"))
        {
            return Shown::kUpdate;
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

    FrameDisplay display;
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

TEST_CASE_FIXTURE(Fixture, "a released screen slides to the top or bottom")
{
    auto& shifts = display.shifts;
    const auto pixels = display.GetPixels();

    WHEN("it's released above the bottom third")
    {
        DragAndRelease(kReleaseToTop);
        REQUIRE(shifts.empty());
        CHECK(display.GetPixels() != pixels);
        AdvanceTimeAndRunLoop(kSlideDuration);

        THEN("it's moved back up in steps, and is still shown")
        {
            CHECK(shifts.size() > 2);
            CHECK(std::ranges::all_of(shifts, [](auto distance) { return distance < 0; }));
            CHECK(std::accumulate(shifts.begin(), shifts.end(), 0) == -kReleaseToTop);
            CHECK(GetShown() == Shown::kClock);
            CHECK(display.GetPixels() == pixels);
        }
        AND_THEN("the thread doesn't continue to wake up for it")
        {
            const auto wakeup = NextWakeupTime();
            CHECK((!wakeup || *wakeup > 5ms));
        }
    }

    WHEN("it's released in the bottom third")
    {
        DragAndRelease(kReleaseToBottom);
        REQUIRE(shifts.empty());
        CHECK(GetShown() == Shown::kClock);
        AdvanceTimeAndRunLoop(kSlideDuration);

        THEN("it's moved down in steps, and then replaced")
        {
            REQUIRE(shifts.size() > 2);
            // The last is when the new screen covers the back again
            shifts.pop_back();
            CHECK(std::ranges::all_of(shifts, [](auto distance) { return distance > 0; }));
            CHECK(GetShown() == Shown::kCalendar);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a slide is finished directly if something else happens")
{
    DragAndRelease(kReleaseToBottom);
    AdvanceTimeAndRunLoop(20ms);
    REQUIRE(GetShown() == Shown::kClock);

    WHEN("the next screen is dragged")
    {
        DragDown();

        THEN("no screen is skipped")
        {
            CHECK(GetShown() == Shown::kGps);
        }
    }

    WHEN("a message arrives")
    {
        post_office.Send<MSG::message>(
            {.id = 1, .source = "SMS", .title = "A title", .body = "Text"});
        RunLoopWhileReady();
        CHECK(GetShown() == Shown::kMessage);
        display.shifts.clear();
        AdvanceTimeAndRunLoop(kSlideDuration);

        THEN("it's not moved, and the new screen is below it")
        {
            CHECK(display.shifts.empty());
            CHECK(GetShown() == Shown::kMessage);

            post_office.Send<MSG::dismiss_message>({.id = 1});
            RunLoopWhileReady();
            CHECK(GetShown() == Shown::kCalendar);
        }
    }

    WHEN("the screen is locked")
    {
        SetLocked(true);

        THEN("the new screen is shown, and returns to the clock as usual")
        {
            CHECK(GetShown() == Shown::kCalendar);
            AdvanceTimeAndRunLoop(kReturnToClockTimeout);
            CHECK(GetShown() == Shown::kClock);
        }
    }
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

TEST_CASE_FIXTURE(Fixture, "updates are accepted while the update screen is shown")
{
    state.Set<AS::battery::soc>(100);
    CHECK_FALSE(state.Get<AS::ota::active>());

    StartUpdate();
    REQUIRE(GetShown() == Shown::kUpdate);
    CHECK(state.Get<AS::ota::active>());

    WHEN("the bar is dragged out")
    {
        Touch(EventType::kTouchDown, 10, kWidth - 10);
        Touch(EventType::kTouchMove, 10, 10);
        Touch(EventType::kTouchUp, 10, 10);
        AdvanceTimeAndRunLoop(1s);

        THEN("it's cancelled, and the menu is back")
        {
            CHECK_FALSE(state.Get<AS::ota::active>());
            CHECK(GetShown() == Shown::kMenu);
        }
    }

    WHEN("it times out")
    {
        state.Set<AS::ota::active>(false);
        RunLoopWhileReady();

        THEN("the menu is back")
        {
            CHECK(GetShown() == Shown::kMenu);
        }
    }

    WHEN("a message is shown on top of it")
    {
        ALLOW_CALL(updater, GetInstructions()).RETURN("Send it");
        post_office.Send<MSG::message>(
            {.id = 1, .source = "SMS", .title = "A title", .body = "Text"});
        RunLoopWhileReady();
        REQUIRE(GetShown() == Shown::kMessage);

        THEN("it's back after the message")
        {
            post_office.Send<MSG::dismiss_message>({.id = 1});
            RunLoopWhileReady();
            CHECK(GetShown() == Shown::kUpdate);
            CHECK(state.Get<AS::ota::active>());
        }

        THEN("it's closed after the message if it has timed out")
        {
            state.Set<AS::ota::active>(false);
            RunLoopWhileReady();
            CHECK(GetShown() == Shown::kMessage);

            post_office.Send<MSG::dismiss_message>({.id = 1});
            RunLoopWhileReady();
            CHECK(GetShown() == Shown::kMenu);
            CHECK_FALSE(state.Get<AS::ota::active>());
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "updates aren't accepted with a low battery")
{
    state.Set<AS::battery::soc>(10);
    StartUpdate();

    CHECK(ShowsLabel(lv_display_get_screen_active(lv_display_get_default()), "Low battery"));
    CHECK_FALSE(state.Get<AS::ota::active>());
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
