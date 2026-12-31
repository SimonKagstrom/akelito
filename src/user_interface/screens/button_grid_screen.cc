#include "button_grid_screen.hh"

#include "clock_label.hh"
#include "i_display_properties.hh"
#include "icons_font.h"
#include "small_numbers_font.h"
#include "ui_colors.hh"
#include "ui_style.hh"

#include <algorithm>
#include <utility>

namespace
{

constexpr auto kDisplay = hal::GetDisplayExtents();

// As on the GPS screen
constexpr auto kButtonSize = 64;
constexpr auto kButtonRadius = 12;
constexpr auto kClockTop = 2;

// Black on the light colors
lv_color_t
ContrastTo(lv_color_t color)
{
    return color.green != 0 ? ui::kBlack : ui::kWhite;
}

} // namespace

ButtonGridScreen::ButtonGridScreen(lv_display_t* display,
                                   IScreenNavigator& navigator,
                                   ApplicationState& state,
                                   lv_color_t background,
                                   ButtonConfigurations buttons)
    : ScreenBase(display, navigator)
    , m_state(state)
    , m_background(background)
    , m_foreground(ContrastTo(background))
{
    ui::StyleScreen(m_screen);
    lv_obj_set_style_bg_color(m_screen, m_background, LV_PART_MAIN);

    m_clock_label = ui::CreateLabel(m_screen, &small_numbers_font, "--:--");
    lv_obj_set_style_text_color(m_clock_label, m_foreground, LV_PART_MAIN);
    lv_obj_align(m_clock_label, LV_ALIGN_TOP_MID, 0, kClockTop);

    // Rows of buttons, spread out below the clock
    const auto grid_top = kClockTop + lv_font_get_line_height(&small_numbers_font);
    auto grid = ui::CreateContainer(m_screen);
    lv_obj_set_size(grid, kDisplay.width, kDisplay.height - grid_top);
    lv_obj_align(grid, LV_ALIGN_TOP_MID, 0, grid_top);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(
        grid, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_SPACE_EVENLY);

    std::ranges::transform(buttons, m_buttons.begin(), [grid](auto& configuration) {
        return CreateButton(grid, std::move(configuration));
    });
}

std::optional<milliseconds>
ButtonGridScreen::Update()
{
    ui::UpdateClockLabel(m_clock_label, m_state);

    const auto locked = m_state.Get<AS::screen_locked>();
    if (locked != m_locked)
    {
        m_locked = locked;
        // There are no more touch events when locked
        m_touch_tracker.Cancel();
        SetButtonColors(locked);
    }

    // The values wake the thread when they change
    return std::nullopt;
}

void
ButtonGridScreen::HandleInput(const hal::IInput::Event& event)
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
ButtonGridScreen::OnDeactivation()
{
    // The rest of the touch goes to the screen on top
    m_touch_tracker.Cancel();
}

void
ButtonGridScreen::SetButtonColors(bool locked)
{
    for (const auto& button : m_buttons)
    {
        lv_obj_set_style_bg_color(
            button.container, locked ? m_foreground : button.color, LV_PART_MAIN);
        lv_obj_set_style_text_color(
            button.icon, locked ? m_background : ContrastTo(button.color), LV_PART_MAIN);
    }
}

ButtonGridScreen::Button
ButtonGridScreen::CreateButton(lv_obj_t* parent, ButtonConfiguration configuration)
{
    Button button {.color = configuration.color, .on_press = std::move(configuration.on_press)};

    button.container = ui::CreateContainer(parent);
    lv_obj_set_size(button.container, kButtonSize, kButtonSize);
    lv_obj_set_style_radius(button.container, kButtonRadius, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button.container, LV_OPA_COVER, LV_PART_MAIN);

    button.icon = ui::CreateLabel(button.container, &icons_font, configuration.icon);
    lv_obj_center(button.icon);

    return button;
}
