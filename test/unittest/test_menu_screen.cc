#include "i_display_properties.hh"
#include "icons_font_symbols.hh"
#include "mock_time.hh"
#include "screen_labels.hh"
#include "screens/menu_screen.hh"
#include "test.hh"
#include "ui_colors.hh"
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

// Where the clock is, not on any button
constexpr auto kOutside = Point {kWidth / 2, 10};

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

        state.Set<AS::screen_locked>(false);
        display = ui::CreateRowDisplay(no_display, buffer, kWidth, kHeight);
        screen = std::make_unique<MenuScreen>(
            display,
            navigator,
            state,
            [this]() { info_count++; },
            [this]() { settings_count++; },
            [this]() { find_phone_count++; },
            [this]() { update_count++; });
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

    lv_obj_t* Icon(std::string_view icon)
    {
        auto label = FindLabel(lv_display_get_screen_active(display), icon);
        REQUIRE(label);

        return label;
    }

    Point ButtonCenter(std::string_view icon)
    {
        lv_area_t area;
        lv_obj_get_coords(lv_obj_get_parent(Icon(icon)), &area);

        return {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
    }

    bool HasColors(std::string_view icon, lv_color_t button_color, lv_color_t icon_color)
    {
        auto label = Icon(icon);

        return lv_color_eq(lv_obj_get_style_bg_color(lv_obj_get_parent(label), LV_PART_MAIN),
                           button_color) &&
               lv_color_eq(lv_obj_get_style_text_color(label, LV_PART_MAIN), icon_color);
    }

    bool Shows(std::string_view text)
    {
        return ShowsLabel(lv_display_get_screen_active(display), text);
    }

    NoDisplay no_display;
    alignas(LV_DRAW_BUF_ALIGN) std::array<uint16_t, kWidth * 16> buffer {};
    NoNavigator navigator;
    ApplicationState state;
    int info_count {0};
    int settings_count {0};
    int find_phone_count {0};
    int update_count {0};
    lv_display_t* display {nullptr};
    std::unique_ptr<IScreen> screen;
};

} // namespace

TEST_SUITE_BEGIN("menu_screen");

TEST_CASE_FIXTURE(Fixture, "each menu button does its own thing")
{
    Tap(kOutside);
    CHECK(settings_count == 0);
    Tap(ButtonCenter(kSettings));
    CHECK(settings_count == 1);
    CHECK(info_count == 0);
    CHECK(find_phone_count == 0);
    CHECK(update_count == 0);

    Tap(ButtonCenter(kInfo));
    CHECK(info_count == 1);
    CHECK(find_phone_count == 0);
    CHECK(update_count == 0);

    Tap(ButtonCenter(kMobileSound));
    CHECK(info_count == 1);
    CHECK(find_phone_count == 1);
    CHECK(update_count == 0);

    Tap(ButtonCenter(kSystemUpdateAlt));
    CHECK(info_count == 1);
    CHECK(find_phone_count == 1);
    CHECK(update_count == 1);

    // And again
    Tap(ButtonCenter(kInfo));
    Tap(ButtonCenter(kMobileSound));
    Tap(ButtonCenter(kSystemUpdateAlt));
    CHECK(settings_count == 1);
    CHECK(info_count == 2);
    CHECK(find_phone_count == 2);
    CHECK(update_count == 2);
}

TEST_CASE_FIXTURE(Fixture, "a tap must start and end on the same menu button")
{
    const auto info = ButtonCenter(kInfo);

    for (auto other : {kOutside,
                       ButtonCenter(kSettings),
                       ButtonCenter(kMobileSound),
                       ButtonCenter(kSystemUpdateAlt)})
    {
        Touch(EventType::kTouchDown, info);
        Touch(EventType::kTouchUp, other);
        CHECK(info_count == 0);

        Touch(EventType::kTouchDown, other);
        Touch(EventType::kTouchUp, info);
        CHECK(info_count == 0);
    }
}

TEST_CASE_FIXTURE(Fixture, "a touch on the menu is interrupted")
{
    const auto info = ButtonCenter(kInfo);

    Touch(EventType::kTouchDown, info);

    WHEN("the screen is locked")
    {
        state.Set<AS::screen_locked>(true);
        Update();
    }
    WHEN("another screen is shown on top")
    {
        screen->Deactivate();
        screen->Activate();
    }

    // THEN the button isn't pressed
    Touch(EventType::kTouchUp, info);
    CHECK(info_count == 0);
}

TEST_CASE_FIXTURE(Fixture, "the menu buttons are inverted while the screen is locked")
{
    for (auto icon : {kInfo, kSettings, kMobileSound, kSystemUpdateAlt})
    {
        CHECK(HasColors(icon, ui::kGreen, ui::kBlack));
    }

    state.Set<AS::screen_locked>(true);
    Update();
    for (auto icon : {kInfo, kSettings, kMobileSound, kSystemUpdateAlt})
    {
        CHECK(HasColors(icon, ui::kBlack, ui::kWhite));
    }

    state.Set<AS::screen_locked>(false);
    Update();
    for (auto icon : {kInfo, kSettings, kMobileSound, kSystemUpdateAlt})
    {
        CHECK(HasColors(icon, ui::kGreen, ui::kBlack));
    }
}

TEST_CASE_FIXTURE(Fixture, "the time is shown on the menu, except during calls")
{
    CHECK(Shows("--:--"));

    // 1970-01-01 10:09
    state.Set<AS::clock>(10 * 3600 + 9 * 60);
    Update();
    CHECK(Shows("10:09"));

    state.Set<AS::call_ongoing>(true);
    Update();
    CHECK_FALSE(Shows("10:09"));

    state.Set<AS::call_ongoing>(false);
    Update();
    CHECK(Shows("10:09"));
}

TEST_SUITE_END();
