#include "settings_screen.hh"

#include "ui_colors.hh"
#include "ui_style.hh"

#include <cstdlib>

namespace
{

constexpr auto kPadding = 8;
// In line with the title
constexpr auto kSidePadding = 4;
constexpr auto kTextGap = 6;

constexpr auto kSwitchWidth = 64;
constexpr auto kSwitchHeight = 32;
constexpr auto kSwitchBorder = 2;
// Between the edge of the switch and the knob
constexpr auto kKnobInset = 6;

// Otherwise it's a drag or a swipe
constexpr auto kMaxTapMovement = 10;

} // namespace

SettingsScreen::SettingsScreen(lv_display_t* display,
                               IScreenNavigator& navigator,
                               os::TimerManager& timer_manager,
                               ApplicationState& state)
    : DismissibleScreen(display, navigator, timer_manager, state)
{
    // As the other messages from the watch itself
    SetColor(SourceToColor("Akelito"));
    SetTitle("Settings");

    auto list = ui::CreateContainer(m_body);
    lv_obj_set_size(list, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);

    m_toggles = {
        CreateToggle<AS::configuration::navigation_buzz>(list, "Buzz on navigation"),
    };
}

std::optional<milliseconds>
SettingsScreen::Update()
{
    for (const auto& toggle : m_toggles)
    {
        lv_obj_set_state(toggle.toggle_switch, LV_STATE_CHECKED, toggle.is_on());
    }

    return DismissibleScreen::Update();
}

void
SettingsScreen::HandleInput(const hal::IInput::Event& event)
{
    RestartInactivityTimer();
    DismissibleScreen::HandleInput(event);

    const auto touch = m_touch_tracker.OnInput(event);
    if (!touch || touch->phase != TouchTracker::Phase::kUp ||
        std::abs(touch->dx) > kMaxTapMovement || std::abs(touch->dy) > kMaxTapMovement)
    {
        return;
    }

    // The bar covers scrolled settings
    if (!ui::IsAt(m_body, touch->start_x, touch->start_y))
    {
        return;
    }

    for (const auto& toggle : m_toggles)
    {
        if (ui::IsAt(toggle.container, touch->start_x, touch->start_y))
        {
            toggle.on_toggle();
            return;
        }
    }
}

void
SettingsScreen::OnActivation()
{
    RestartInactivityTimer();
}

void
SettingsScreen::OnDeactivation()
{
    m_inactivity_timer = nullptr;
    // The rest of the touch goes to the screen on top
    m_touch_tracker.Cancel();
    DismissibleScreen::OnDeactivation();
}

void
SettingsScreen::OnDismissed()
{
    m_navigator.Pop();
}

void
SettingsScreen::RestartInactivityTimer()
{
    m_inactivity_timer = m_timer_manager.StartTimer(kInactivityTimeout, [this]() {
        // On top, since it's stopped otherwise
        m_navigator.Pop();

        return std::nullopt;
    });
}

SettingsScreen::Toggle
SettingsScreen::CreateToggle(lv_obj_t* parent,
                             const char* text,
                             std::function<bool()> is_on,
                             std::function<void()> on_toggle)
{
    Toggle toggle {.is_on = std::move(is_on), .on_toggle = std::move(on_toggle)};

    toggle.container = ui::CreateContainer(parent);
    lv_obj_set_size(toggle.container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(toggle.container, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        toggle.container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(toggle.container, kPadding, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(toggle.container, kSidePadding, LV_PART_MAIN);
    lv_obj_set_style_pad_row(toggle.container, kTextGap, LV_PART_MAIN);

    // Left-aligned, by filling the width. The switch is centered
    auto label = ui::CreateLabel(toggle.container, nullptr, text);
    lv_obj_set_width(label, lv_pct(100));

    // Without the theme, which has colors that the display lacks. Outlined when off, and filled
    // when on
    auto toggle_switch = lv_switch_create(toggle.container);
    lv_obj_remove_style_all(toggle_switch);
    lv_obj_set_size(toggle_switch, kSwitchWidth, kSwitchHeight);
    for (auto part : {LV_PART_MAIN, LV_PART_INDICATOR, LV_PART_KNOB})
    {
        lv_obj_set_style_radius(toggle_switch, LV_RADIUS_CIRCLE, part);
    }

    lv_obj_set_style_border_color(toggle_switch, ui::kWhite, LV_PART_MAIN);
    lv_obj_set_style_border_width(toggle_switch, kSwitchBorder, LV_PART_MAIN);

    lv_obj_set_style_bg_color(toggle_switch, ui::kGreen, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(toggle_switch,
                            LV_OPA_COVER,
                            static_cast<lv_style_selector_t>(LV_PART_INDICATOR) | LV_STATE_CHECKED);

    lv_obj_set_style_bg_color(toggle_switch, ui::kWhite, LV_PART_KNOB);
    lv_obj_set_style_bg_color(toggle_switch,
                              ui::kBlack,
                              static_cast<lv_style_selector_t>(LV_PART_KNOB) | LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(toggle_switch, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_pad_all(toggle_switch, -kKnobInset, LV_PART_KNOB);

    toggle.toggle_switch = toggle_switch;

    return toggle;
}
