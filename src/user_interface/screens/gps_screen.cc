#include "gps_screen.hh"

#include "clock_label.hh"
#include "distance_font.h"
#include "distance_string.hh"
#include "i_display_properties.hh"
#include "icons_font.h"
#include "icons_font_symbols.hh"
#include "message_font.h"
#include "small_numbers_font.h"
#include "ui_colors.hh"
#include "ui_style.hh"
#include "workout_font.h"

#include <fmt/format.h>
#include <string_view>

namespace
{

constexpr auto kDisplay = hal::GetDisplayExtents();

constexpr auto kButtonSize = 64;
constexpr auto kButtonRadius = 12;
constexpr auto kButtonMargin = 6;

constexpr auto kGpsButtonColor = ui::kGreen;
constexpr auto kPlayButtonColor = ui::kGreen;
constexpr auto kPauseButtonColor = ui::kYellow;
constexpr auto kStopButtonColor = ui::kRed;
// All buttons, since they can't be pressed while the screen is locked
constexpr auto kLockedButtonColor = ui::kWhite;

// After the main button changed, so that e.g., a double-tap on pause doesn't resume
constexpr auto kMainActionChangeGuard = 1s;

constexpr auto kSearchingInterval = 2s;
constexpr auto kSearchingMaxDots = 3;
constexpr auto kSearchingMaxLength = std::string_view("Searching...").size();

// As on the message screen
constexpr auto kClockTop = 2;

// "5:23", or "1:05:23" from one hour
std::string
DurationToString(uint32_t seconds)
{
    const auto minutes = seconds / 60;

    if (minutes < 60)
    {
        return fmt::format("{}:{:02}", minutes, seconds % 60);
    }

    return fmt::format("{}:{:02}:{:02}", minutes / 60, minutes % 60, seconds % 60);
}

struct ValueLabels
{
    lv_obj_t* value;
    lv_obj_t* unit;
};

// A small label last in the row, on the same baseline as the value
lv_obj_t*
AddSmallLabel(lv_obj_t* row, const lv_font_t& value_font, const char* text)
{
    auto label = ui::CreateLabel(row, &message_font, text);

    // Bottom-aligned, so move it to the baseline
    lv_obj_set_style_translate_y(
        label, message_font.base_line - value_font.base_line, LV_PART_MAIN);

    return label;
}

// The value, and the unit after it
ValueLabels
CreateValueWithUnit(lv_obj_t* parent, const lv_font_t& font, const char* unit)
{
    auto row = ui::CreateContainer(parent);
    lv_obj_set_size(row, LV_SIZE_CONTENT, lv_font_get_line_height(&font));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);

    auto value_label = ui::CreateLabel(row, &font);
    auto unit_label = AddSmallLabel(row, font, unit);

    return {.value = value_label, .unit = unit_label};
}

// Fill the width with the row of the value, and add a small label at the right edge
lv_obj_t*
AddRightLabel(lv_obj_t* value_label, const lv_font_t& value_font, const char* text)
{
    auto row = lv_obj_get_parent(value_label);
    lv_obj_set_width(row, lv_pct(100));

    auto label = AddSmallLabel(row, value_font, text);
    lv_obj_set_flex_grow(label, 1);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);

    return label;
}

} // namespace

GpsScreen::GpsScreen(lv_display_t* display,
                     IScreenNavigator& navigator,
                     os::TimerManager& timer_manager,
                     ApplicationState& state)
    : ScreenBase(display, navigator)
    , m_timer_manager(timer_manager)
    , m_state(state)
    , m_track_view(m_screen, state)
{
    ui::StyleScreen(m_screen);

    m_clock_label = ui::CreateLabel(m_screen, &small_numbers_font, "--:--");
    lv_obj_align(m_clock_label, LV_ALIGN_TOP_MID, 0, kClockTop);

    // Between the clock and the buttons
    const auto stats_top = kClockTop + lv_font_get_line_height(&small_numbers_font);
    const auto stats_height = kDisplay.height - stats_top - kButtonSize - kButtonMargin;

    // As wide as the longest text. The font is monospaced
    m_gps_status_label = ui::CreateLabel(m_screen, &workout_font);
    lv_label_set_long_mode(m_gps_status_label, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_width(m_gps_status_label,
                     kSearchingMaxLength * lv_font_get_glyph_width(&workout_font, '.', 0));
    lv_obj_align(m_gps_status_label,
                 LV_ALIGN_TOP_MID,
                 0,
                 stats_top + (stats_height - lv_font_get_line_height(&workout_font)) / 2);

    // Lines, spread out. The distance is centered
    m_stats = ui::CreateContainer(m_screen);
    lv_obj_set_size(m_stats, kDisplay.width, stats_height);
    lv_obj_align(m_stats, LV_ALIGN_TOP_MID, 0, stats_top);
    // In line with the left button
    lv_obj_set_style_pad_hor(m_stats, kButtonMargin, LV_PART_MAIN);
    lv_obj_set_flex_flow(m_stats, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        m_stats, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const auto distance = CreateValueWithUnit(m_stats, distance_font, "");
    m_distance_label = distance.value;
    m_distance_unit_label = distance.unit;

    m_time_label = CreateValueWithUnit(m_stats, workout_font, "").value;
    m_pace_label = CreateValueWithUnit(m_stats, workout_font, "/km").value;
    // The unit is below, since both don't fit after the time from one hour
    m_steps_label = AddRightLabel(m_time_label, workout_font, "");
    AddRightLabel(m_pace_label, workout_font, "steps");

    m_main_button = CreateButton();
    m_stop_button = CreateButton();
    SetButton(m_stop_button, Action::kStop, LV_ALIGN_BOTTOM_RIGHT);

    static_assert(TrackBitmap::kHeight <= kButtonSize);
    static_assert(TrackBitmap::kWidth + kButtonSize + 3 * kButtonMargin <= kDisplay.width);
    // The border is in the margin
    static_assert(TrackView::kBorder <= kButtonMargin);
    constexpr auto kTrackMargin = kButtonMargin - TrackView::kBorder;
    lv_obj_align(m_track_view.GetObject(), LV_ALIGN_BOTTOM_RIGHT, -kTrackMargin, -kTrackMargin);
}

std::optional<milliseconds>
GpsScreen::Update()
{
    ui::UpdateClockLabel(m_clock_label, m_state);

    const auto mode = GetMode();
    const auto locked = m_state.Get<AS::screen_locked>();
    if (mode != m_mode || locked != m_locked)
    {
        SetMode(mode);
        SetButtonColors(locked);
    }
    // The GPS can go silent or start talking while searching, without changing the mode
    else if (mode == Mode::kSearching &&
             lv_label_get_text(m_main_button.icon) != GetIcon(Action::kDisableGps))
    {
        lv_label_set_text_static(m_main_button.icon, GetIcon(Action::kDisableGps));
    }
    UpdateStats();
    m_track_view.Update();

    // The values wake the thread when they change
    return std::nullopt;
}

GpsScreen::Mode
GpsScreen::GetMode() const
{
    // First, since a workout goes on if the fix is lost
    switch (m_state.Get<AS::workout::control>())
    {
    case WorkoutControl::kRunning:
        return Mode::kRunning;
    case WorkoutControl::kPaused:
        return Mode::kPaused;
    case WorkoutControl::kOff:
    case WorkoutControl::kValueCount:
        break;
    }

    if (!m_state.Get<AS::gps::enabled>())
    {
        return Mode::kOff;
    }

    return m_state.Get<AS::gps::status>() == GpsStatus::kPositionValid ? Mode::kReady
                                                                       : Mode::kSearching;
}

void
GpsScreen::SetMode(Mode mode)
{
    // Not when the screen is shown
    const auto previous_action = m_mode ? std::optional(m_main_button.action) : std::nullopt;

    m_mode = mode;
    // The button might have changed under the finger, or the screen been locked
    m_touch_tracker.Cancel();
    m_searching_timer = nullptr;

    const auto in_workout = mode == Mode::kRunning || mode == Mode::kPaused;
    lv_obj_set_hidden(m_stats, !in_workout);
    lv_obj_set_hidden(m_gps_status_label, mode != Mode::kOff && mode != Mode::kSearching);
    lv_obj_set_hidden(m_stop_button.container, mode != Mode::kPaused);
    lv_obj_set_hidden(m_track_view.GetObject(), mode != Mode::kRunning);

    switch (mode)
    {
    case Mode::kOff:
        SetButton(m_main_button, Action::kEnableGps, LV_ALIGN_BOTTOM_LEFT);
        ui::SetText(m_gps_status_label, "GPS off");
        lv_obj_set_style_text_align(m_gps_status_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        break;
    case Mode::kSearching:
        SetButton(m_main_button, Action::kDisableGps, LV_ALIGN_BOTTOM_LEFT);
        StartSearchingAnimation();
        // Not centered, since it would move with the dots
        lv_obj_set_style_text_align(m_gps_status_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
        break;
    case Mode::kReady:
        SetButton(m_main_button, Action::kPlay, LV_ALIGN_BOTTOM_LEFT);
        break;
    case Mode::kRunning:
        SetButton(m_main_button, Action::kPause, LV_ALIGN_BOTTOM_LEFT);
        break;
    case Mode::kPaused:
        SetButton(m_main_button, Action::kPlay, LV_ALIGN_BOTTOM_LEFT);
        break;
    }

    if (previous_action && previous_action != m_main_button.action)
    {
        m_main_action_changed_at = os::GetTimeStamp();
    }
}

void
GpsScreen::StartSearchingAnimation()
{
    m_searching_dots = 0;
    ShowSearching();

    m_searching_timer =
        m_timer_manager.StartTimer(kSearchingInterval, [this]() -> std::optional<milliseconds> {
            // Changed while on the hidden home screen, which isn't updated
            if (GetMode() != Mode::kSearching)
            {
                return std::nullopt;
            }

            m_searching_dots = (m_searching_dots + 1) % (kSearchingMaxDots + 1);
            ShowSearching();

            return kSearchingInterval;
        });
}

void
GpsScreen::ShowSearching()
{
    ui::SetText(
        m_gps_status_label,
        fmt::format("Searching{}", std::string_view("...", m_searching_dots)).c_str());
}

void
GpsScreen::OnDeactivation()
{
    // Restarted by the next Update(), if still searching
    m_searching_timer = nullptr;
    m_mode = std::nullopt;
}

void
GpsScreen::SetButtonColors(bool locked)
{
    m_locked = locked;

    for (const auto& button : {m_main_button, m_stop_button})
    {
        const auto color = locked ? kLockedButtonColor : GetColor(button.action);

        lv_obj_set_style_bg_color(button.container, color, LV_PART_MAIN);
        // Black on the light colors
        lv_obj_set_style_text_color(
            button.icon, color.green != 0 ? ui::kBlack : ui::kWhite, LV_PART_MAIN);
    }
}

lv_color_t
GpsScreen::GetColor(Action action)
{
    switch (action)
    {
    case Action::kEnableGps:
    case Action::kDisableGps:
        break;
    case Action::kPlay:
        return kPlayButtonColor;
    case Action::kPause:
        return kPauseButtonColor;
    case Action::kStop:
        return kStopButtonColor;
    }

    return kGpsButtonColor;
}

void
GpsScreen::UpdateStats()
{
    const auto pace = m_state.Get<AS::workout::pace>();
    const auto [value, unit] = DistanceToValueAndUnit(m_state.Get<AS::workout::distance>());

    ui::SetText(m_distance_label, value.c_str());
    ui::SetText(m_distance_unit_label, unit.c_str());
    ui::SetText(m_time_label, DurationToString(m_state.Get<AS::workout::time>()).c_str());
    ui::SetText(m_steps_label, fmt::format("{}", m_state.Get<AS::workout::steps>()).c_str());
    ui::SetText(m_pace_label, pace == 0 ? "-:--" : DurationToString(pace).c_str());
}

void
GpsScreen::HandleInput(const hal::IInput::Event& event)
{
    const auto touch = m_touch_tracker.OnInput(event);
    if (!touch || touch->phase != TouchTracker::Phase::kUp)
    {
        return;
    }

    // Released on the button where it started
    const auto button = ButtonAt(touch->start_x, touch->start_y);
    if (!button || button != ButtonAt(touch->start_x + touch->dx, touch->start_y + touch->dy))
    {
        return;
    }

    if (button == &m_main_button && m_main_action_changed_at &&
        os::GetTimeStamp() - *m_main_action_changed_at < kMainActionChangeGuard)
    {
        return;
    }

    PerformAction(button->action);
}

void
GpsScreen::PerformAction(Action action)
{
    switch (action)
    {
    case Action::kEnableGps:
        m_state.Set<AS::gps::enabled>(true);
        break;
    case Action::kDisableGps:
        m_state.Set<AS::gps::enabled>(false);
        break;
    case Action::kPlay:
        m_state.Set<AS::workout::control>(WorkoutControl::kRunning);
        break;
    case Action::kPause:
        m_state.Set<AS::workout::control>(WorkoutControl::kPaused);
        break;
    case Action::kStop:
        // Later: ask first
        m_state.Set<AS::workout::control>(WorkoutControl::kOff);
        m_state.Set<AS::gps::enabled>(false);
        break;
    }
}

GpsScreen::Button
GpsScreen::CreateButton()
{
    Button button;

    button.container = ui::CreateContainer(m_screen);
    lv_obj_set_size(button.container, kButtonSize, kButtonSize);
    lv_obj_set_style_radius(button.container, kButtonRadius, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button.container, LV_OPA_COVER, LV_PART_MAIN);

    button.icon = ui::CreateLabel(button.container, &icons_font);
    lv_obj_center(button.icon);

    return button;
}

const char*
GpsScreen::GetIcon(Action action) const
{
    using namespace icons_font_symbols;

    switch (action)
    {
    case Action::kEnableGps:
        break;
    case Action::kDisableGps:
        // No data from the GPS at all, or no fix yet
        return m_state.Get<AS::gps::status>() == GpsStatus::kSilent ? kWrongLocation
                                                                    : kNotListedLocation;
    case Action::kPlay:
        return kPlayArrow;
    case Action::kPause:
        return kPause;
    case Action::kStop:
        return kStop;
    }

    return kLocationOff;
}

void
GpsScreen::SetButton(Button& button, Action action, lv_align_t align)
{
    button.action = action;
    lv_label_set_text_static(button.icon, GetIcon(action));

    auto x = 0;
    if (align == LV_ALIGN_BOTTOM_LEFT)
    {
        x = kButtonMargin;
    }
    else if (align == LV_ALIGN_BOTTOM_RIGHT)
    {
        x = -kButtonMargin;
    }
    lv_obj_align(button.container, align, x, -kButtonMargin);
}

const GpsScreen::Button*
GpsScreen::ButtonAt(int x, int y) const
{
    for (auto button : {&m_main_button, &m_stop_button})
    {
        if (ui::IsAt(button->container, x, y))
        {
            return button;
        }
    }

    return nullptr;
}
