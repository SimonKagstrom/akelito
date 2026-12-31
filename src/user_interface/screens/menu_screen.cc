#include "menu_screen.hh"

#include "clock_label.hh"
#include "i_display_properties.hh"
#include "icons_font.h"
#include "icons_font_symbols.hh"
#include "small_numbers_font.h"
#include "ui_colors.hh"
#include "ui_style.hh"

namespace
{

constexpr auto kDisplay = hal::GetDisplayExtents();

// As on the GPS screen
constexpr auto kButtonSize = 64;
constexpr auto kButtonRadius = 12;
constexpr auto kClockTop = 2;

constexpr auto kButtonColor = ui::kGreen;
constexpr auto kIconColor = ui::kBlack;
// The inverse of the GPS screen, since the background is white
constexpr auto kLockedButtonColor = ui::kBlack;
constexpr auto kLockedIconColor = ui::kWhite;

} // namespace

MenuScreen::MenuScreen(lv_display_t* display,
                       IScreenNavigator& navigator,
                       ApplicationState& state,
                       std::function<void()> on_info,
                       std::function<void()> on_settings,
                       std::function<void()> on_find_phone,
                       std::function<void()> on_update)
    : ScreenBase(display, navigator)
    , m_state(state)
{
    ui::StyleScreen(m_screen);
    // Every second home screen is white, to tell them apart when dragged
    lv_obj_set_style_bg_color(m_screen, ui::kWhite, LV_PART_MAIN);

    m_clock_label = ui::CreateLabel(m_screen, &small_numbers_font, "--:--");
    lv_obj_set_style_text_color(m_clock_label, ui::kBlack, LV_PART_MAIN);
    lv_obj_align(m_clock_label, LV_ALIGN_TOP_MID, 0, kClockTop);

    // Rows of buttons, spread out below the clock
    const auto buttons_top = kClockTop + lv_font_get_line_height(&small_numbers_font);
    auto buttons = ui::CreateContainer(m_screen);
    lv_obj_set_size(buttons, kDisplay.width, kDisplay.height - buttons_top);
    lv_obj_align(buttons, LV_ALIGN_TOP_MID, 0, buttons_top);
    lv_obj_set_flex_flow(buttons, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(
        buttons, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_SPACE_EVENLY);

    m_buttons = {
        CreateButton(buttons, icons_font_symbols::kInfo, std::move(on_info)),
        CreateButton(buttons, icons_font_symbols::kSettings, std::move(on_settings)),
        CreateButton(buttons, icons_font_symbols::kMobileSound, std::move(on_find_phone)),
        CreateButton(buttons, icons_font_symbols::kSystemUpdateAlt, std::move(on_update)),
    };
}

std::optional<milliseconds>
MenuScreen::Update()
{
    ui::UpdateClockLabel(m_clock_label, m_state);

    const auto locked = m_state.Get<AS::screen_locked>();
    if (locked != m_locked)
    {
        m_locked = locked;
        // There are no more touch events when locked
        m_touch_tracker.Cancel();
        for (const auto& button : m_buttons)
        {
            lv_obj_set_style_bg_color(
                button.container, locked ? kLockedButtonColor : kButtonColor, LV_PART_MAIN);
            lv_obj_set_style_text_color(
                button.icon, locked ? kLockedIconColor : kIconColor, LV_PART_MAIN);
        }
    }

    // The values wake the thread when they change
    return std::nullopt;
}

void
MenuScreen::HandleInput(const hal::IInput::Event& event)
{
    const auto touch = m_touch_tracker.OnInput(event);
    if (!touch || touch->phase != TouchTracker::Phase::kUp)
    {
        return;
    }

    for (const auto& button : m_buttons)
    {
        // Released on the button where it started
        if (ui::IsAt(button.container, touch->start_x, touch->start_y) &&
            ui::IsAt(button.container, touch->start_x + touch->dx, touch->start_y + touch->dy))
        {
            button.on_press();
            return;
        }
    }
}

void
MenuScreen::OnDeactivation()
{
    // The rest of the touch goes to the screen on top
    m_touch_tracker.Cancel();
}

MenuScreen::Button
MenuScreen::CreateButton(lv_obj_t* parent, const char* icon, std::function<void()> on_press)
{
    Button button {.on_press = std::move(on_press)};

    button.container = ui::CreateContainer(parent);
    lv_obj_set_size(button.container, kButtonSize, kButtonSize);
    lv_obj_set_style_radius(button.container, kButtonRadius, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button.container, LV_OPA_COVER, LV_PART_MAIN);

    button.icon = ui::CreateLabel(button.container, &icons_font, icon);
    lv_obj_center(button.icon);

    return button;
}
