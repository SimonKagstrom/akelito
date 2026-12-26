#include "clock_screen.hh"

#include "distance_string.hh"
#include "distance_font.h"
#include "hourly_histogram_screen.hh"
#include "i_display_properties.hh"
#include "icons_font.h"
#include "icons_font_big.h"
#include "icons_font_big_symbols.hh"
#include "icons_font_symbols.hh"
#include "message_font.h"
#include "numbers_font.h"
#include "small_numbers_font.h"
#include "time_string.hh"
#include "ui_colors.hh"
#include "ui_style.hh"

#include <array>
#include <utility>

namespace
{

constexpr auto kDisplay = hal::GetDisplayExtents();

constexpr auto kSecondsPerDay = 24 * 60 * 60;
constexpr auto kTimeShadowOffset = 1;

// The box in the colour of the next calendar event, left of its text
constexpr auto kCalendarMargin = 4;
constexpr auto kCalendarBoxRadius = 3;
constexpr auto kCalendarBoxGap = 4;

// Navigation: the time at the top, below the indicator dots in the corners, and the turn row
// and street under it
constexpr auto kNavigationTop = 6;
constexpr auto kTurnRowMargin = 4;
constexpr auto kStreetMargin = 4;

// Indexed by TurnSymbol, empty for kNone
constexpr auto kTurnSymbols = std::array {
    "",
    icons_font_big_symbols::kLocationOn, // kDestination
    icons_font_big_symbols::kStraight,
    icons_font_big_symbols::kTurnRight,
    icons_font_big_symbols::kTurnLeft,
    icons_font_big_symbols::kTurnSharpRight,
    icons_font_big_symbols::kTurnSharpLeft,
    icons_font_big_symbols::kTurnSlightRight,
    icons_font_big_symbols::kTurnSlightLeft,
    icons_font_big_symbols::kUTurnRight,
    icons_font_big_symbols::kUTurnLeft,
    icons_font_big_symbols::kRampRight,
    icons_font_big_symbols::kRampLeft,
    icons_font_big_symbols::kForkRight,
    icons_font_big_symbols::kForkLeft,
    icons_font_big_symbols::kStraight, // kRoundaboutStraight
    icons_font_big_symbols::kRoundaboutRight,
    icons_font_big_symbols::kRoundaboutLeft,
    icons_font_big_symbols::kMerge,
};

static_assert(kTurnSymbols.size() == std::to_underlying(TurnSymbol::kValueCount));

// The code point of a Material Symbols icon, which are all 3-byte UTF-8
constexpr uint32_t
IconCodePoint(const char* icon)
{
    return (static_cast<uint32_t>(icon[0] & 0x0f) << 12) |
           (static_cast<uint32_t>(icon[1] & 0x3f) << 6) | static_cast<uint32_t>(icon[2] & 0x3f);
}

static_assert(IconCodePoint(icons_font_big_symbols::kStraight) == 0xeb95);

// From the bottom of the turn symbol label up to where most arrows end, e.g., the stem of the
// straight arrow. Some, e.g., the roundabouts, end a bit higher
int32_t
TurnSymbolBottomInset()
{
    lv_font_glyph_dsc_t dsc {};
    lv_font_get_glyph_dsc(
        &icons_font_big, &dsc, IconCodePoint(icons_font_big_symbols::kStraight), 0);

    return icons_font_big.base_line + dsc.ofs_y;
}

lv_obj_t*
CreateFullScreenContainer(lv_obj_t* parent)
{
    auto obj = ui::CreateContainer(parent);

    lv_obj_set_size(obj, kDisplay.width, kDisplay.height);
    lv_obj_set_scrollable(obj, false);

    return obj;
}

// The icon, or nullptr if none
const char*
GetWeatherIcon(WeatherCondition condition, bool night)
{
    using namespace icons_font_symbols;

    switch (condition)
    {
    case WeatherCondition::kClear:
        return night ? kClearNight : kSunny;
    case WeatherCondition::kFewClouds:
        return night ? kPartlyCloudyNight : kPartlyCloudyDay;
    case WeatherCondition::kCloudy:
        return kCloud;
    case WeatherCondition::kOvercast:
        return kCloudyFilled;
    case WeatherCondition::kFog:
        return kFoggy;
    case WeatherCondition::kWindy:
        return kAir;
    case WeatherCondition::kDrizzle:
        return kRainyLight;
    case WeatherCondition::kRain:
        return kRainy;
    case WeatherCondition::kShowers:
        return kRainyHeavy;
    case WeatherCondition::kSleet:
        return kRainySnow;
    case WeatherCondition::kSnow:
        return kWeatherSnowy;
    case WeatherCondition::kThunderstorm:
        return kThunderstorm;
    case WeatherCondition::kUnknown:
    case WeatherCondition::kValueCount:
        break;
    }

    return nullptr;
}

// Outside sunrise to sunset, by the time of day (should they be from an earlier day)
bool
IsNight(const Weather& weather, uint32_t utc)
{
    if (weather.sunrise == 0 || weather.sunset <= weather.sunrise)
    {
        return false;
    }

    const auto since_sunrise =
        (static_cast<int32_t>(utc - weather.sunrise) % kSecondsPerDay + kSecondsPerDay) %
        kSecondsPerDay;

    return static_cast<uint32_t>(since_sunrise) >= weather.sunset - weather.sunrise;
}

} // namespace

ClockScreen::ClockScreen(lv_display_t* display,
                         IScreenNavigator& navigator,
                         ApplicationState& state,
                         std::span<const DebugHistogram> histograms)
    : ScreenBase(display, navigator)
    , m_state(state)
    , m_histograms(histograms)
{
    ui::StyleScreen(m_screen);

    // First, so that it's drawn below the time. The time is moved left by the shadow offset, to
    // keep the shadow off the screen edge
    m_time_shadow_label = ui::CreateLabel(m_screen, &numbers_font, "--:--");
    lv_obj_align(m_time_shadow_label, LV_ALIGN_CENTER, 0, kTimeShadowOffset);

    m_time_label = ui::CreateLabel(m_screen, &numbers_font, "--:--");
    lv_obj_align(m_time_label, LV_ALIGN_CENTER, -kTimeShadowOffset, 0);

    lv_label_set_recolor(m_time_label, true);

    m_regular_view = CreateFullScreenContainer(m_screen);
    m_navigation_view = CreateFullScreenContainer(m_screen);
    lv_obj_set_hidden(m_navigation_view, true);

    // The space below the time, evenly above the row, the street and the bottom
    const auto time_bottom = kNavigationTop + lv_font_get_line_height(&numbers_font);
    const auto row_height = lv_font_get_line_height(&icons_font_big);
    const auto street_height = lv_font_get_line_height(&message_font);
    const auto gap = (kDisplay.height - time_bottom - row_height - street_height) / 3;

    // The symbol at the left, and at the right a column with the distance at the bottom (flush
    // with the bottom of the symbol), and the call icon above it during calls. Fixed in place,
    // so that the distance grows leftwards, and neither the call icon nor the symbol moves it
    m_turn_row = ui::CreateContainer(m_navigation_view);
    lv_obj_set_size(m_turn_row, kDisplay.width - 2 * kTurnRowMargin, row_height);
    lv_obj_align(m_turn_row, LV_ALIGN_TOP_MID, 0, time_bottom + gap);

    m_turn_symbol_label = ui::CreateLabel(m_turn_row, &icons_font_big);
    lv_obj_align(m_turn_symbol_label, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    // Up from the bottom of the symbol label to the bottom of the arrows, where the value's
    // baseline goes. A translation, which leaves the row's layout as it is
    auto column = ui::CreateContainer(m_turn_row);
    lv_obj_set_size(column, LV_SIZE_CONTENT, row_height);
    lv_obj_align(column, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(column, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_translate_y(
        column, distance_font.base_line - TurnSymbolBottomInset(), LV_PART_MAIN);

    // Where the weather is in the regular view
    m_navigation_call_icon_label =
        ui::CreateLabel(column, &icons_font, icons_font_symbols::kCall);
    lv_obj_set_style_text_color(m_navigation_call_icon_label, ui::kGreen, LV_PART_MAIN);
    lv_obj_set_hidden(m_navigation_call_icon_label, true);

    // The height of the value, also with the unit moved down below
    m_distance_row = ui::CreateContainer(column);
    lv_obj_set_size(m_distance_row, LV_SIZE_CONTENT, lv_font_get_line_height(&distance_font));
    lv_obj_set_flex_flow(m_distance_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        m_distance_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);

    m_distance_value_label = ui::CreateLabel(m_distance_row, &distance_font, "");
    m_distance_unit_label = ui::CreateLabel(m_distance_row, &message_font, "");

    // The labels are bottom-aligned, so move the unit down onto the baseline of the value. What
    // ends up below the container is the unit's descent, which "m" and "km" don't use
    lv_obj_set_style_translate_y(m_distance_unit_label,
                                 message_font.base_line - distance_font.base_line,
                                 LV_PART_MAIN);

    // One line, centered, ending with "..." if too long
    m_street_label = ui::CreateLabel(m_navigation_view, &message_font);
    lv_obj_set_size(m_street_label, kDisplay.width - 2 * kStreetMargin, street_height);
    lv_label_set_long_mode(m_street_label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(m_street_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(m_street_label, LV_ALIGN_BOTTOM_LEFT, kCalendarMargin, -4);

    m_date_label = ui::CreateLabel(m_regular_view, &small_numbers_font, "----------");
    lv_obj_align_to(m_date_label, m_time_label, LV_ALIGN_OUT_BOTTOM_MID, 0, 10);

    // Hidden until there's weather, or the GPS is enabled
    m_status_icon_label = ui::CreateLabel(m_regular_view, &icons_font);
    lv_obj_align(m_status_icon_label, LV_ALIGN_TOP_LEFT, 0, 4);
    lv_obj_set_hidden(m_status_icon_label, true);

    // Right-aligned (grows to the left), vertically centered on the icon
    m_weather_description_label = ui::CreateLabel(m_regular_view, &message_font);
    lv_obj_align(m_weather_description_label, LV_ALIGN_TOP_RIGHT, -4, 4);
    lv_obj_set_hidden(m_weather_description_label, true);


    m_step_label = ui::CreateLabel(m_regular_view, &message_font, "132634 steps");
    // Right-aligned (grows to the left), on the line under the weather description
    lv_obj_align(m_step_label, LV_ALIGN_TOP_RIGHT, -4, 4 + lv_font_get_line_height(&message_font));

    // Where the weather is, but centered
    m_call_icon_label = ui::CreateLabel(m_regular_view, &icons_font, icons_font_symbols::kCall);
    lv_obj_align(m_call_icon_label, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_style_text_color(m_call_icon_label, ui::kGreen, LV_PART_MAIN);
    lv_obj_set_hidden(m_call_icon_label, true);

    // The next calendar event today, at the bottom left: a square box in the event's colour,
    // and the text. Hidden until a calendar has been received
    const auto line_height = lv_font_get_line_height(&message_font);
    const auto box_size = line_height - 4;

    m_calendar_row = ui::CreateContainer(m_regular_view);
    lv_obj_set_size(m_calendar_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(m_calendar_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        m_calendar_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(m_calendar_row, kCalendarBoxGap, LV_PART_MAIN);
    lv_obj_align(m_calendar_row, LV_ALIGN_BOTTOM_LEFT, kCalendarMargin, -4);
    lv_obj_set_hidden(m_calendar_row, true);

    // Hidden without an event
    m_calendar_box = ui::CreatePane(m_calendar_row, kCalendarBoxRadius);
    lv_obj_set_size(m_calendar_box, box_size, box_size);

    // One line, ending with "..." if too long, which needs a fixed size. Not the content width,
    // which is that of the word-wrapped text, i.e., cut at the last word that fits. To the
    // right edge, since the indicators in the corner are below the text
    m_calendar_label = ui::CreateLabel(m_calendar_row, &message_font);
    lv_obj_set_size(m_calendar_label,
                    kDisplay.width - 2 * kCalendarMargin - box_size - kCalendarBoxGap,
                    line_height);
    lv_label_set_long_mode(m_calendar_label, LV_LABEL_LONG_MODE_DOTS);

    // Temporary: shown while the debugger has enabled debug mode, which uses more power
    m_debugger_label = ui::CreateLabel(m_screen, &message_font, "D");
    lv_obj_align(m_debugger_label, LV_ALIGN_BOTTOM_LEFT, 4, 0);
    lv_obj_set_style_text_color(m_debugger_label, ui::kMagenta, LV_PART_MAIN);
    lv_obj_set_hidden(m_debugger_label, true);
}

ClockScreen::~ClockScreen() = default;

std::optional<milliseconds>
ClockScreen::Update()
{
    // Exited, since this is the top (and only) screen. Not deleted on the exit, which is in its own
    // HandleInput()
    m_histogram_screen = nullptr;

    // Zero until a time has been received
    const auto utc = m_state.Get<AS::clock>();
    if (utc != 0)
    {
        constexpr auto clock_color = "00ff00"; // Green
        auto dot_color = "00ff00";             // Green
        auto soc = m_state.Get<AS::battery::soc>();

        if (soc < 40)
        {
            dot_color = "ffff00"; // Yellow
        }

        if (soc < 20)
        {
            dot_color = "ff0000"; // Red
        }


        auto h_m = ClockToHoursMinutesString(utc, m_state.Get<AS::timezone>());
        auto time = fmt::format(
            "#{} {}##{} :##{} {}#", clock_color, h_m.first, dot_color, clock_color, h_m.second);

        ui::SetText(m_time_label, time.c_str());
        // The same width as the time, since the recoloring isn't shown
        ui::SetText(m_time_shadow_label, fmt::format("{}:{}", h_m.first, h_m.second).c_str());
        ui::SetText(m_date_label, ClockToIsoDateString(utc, m_state.Get<AS::timezone>()).c_str());
    }

    lv_obj_set_hidden(m_debugger_label, !m_state.Get<AS::debugger_attached>());

    const auto mode = m_state.Get<AS::navigation::active>() ? Mode::kNavigation : Mode::kRegular;
    if (mode != m_mode)
    {
        SetMode(mode);
    }

    if (mode == Mode::kNavigation)
    {
        UpdateNavigation();
        return std::nullopt;
    }

    const auto call_ongoing = m_state.Get<AS::call_ongoing>();

    lv_obj_set_hidden(m_call_icon_label, !call_ongoing);
    if (call_ongoing)
    {
        lv_obj_set_hidden(m_status_icon_label, true);
        lv_obj_set_hidden(m_weather_description_label, true);
        lv_obj_set_hidden(m_step_label, true);
    }
    else
    {
        lv_obj_set_hidden(m_step_label, false);
        UpdateWeather(utc);
    }

    UpdateCalendar(utc);

    auto steps = m_state.Get<AS::steps_since_midnight>();
    ui::SetText(m_step_label, fmt::format("{} step{}", steps, steps == 1 ? "" : "s").c_str());

    return std::nullopt;
}

void
ClockScreen::SetMode(Mode mode)
{
    m_mode = mode;

    lv_obj_set_hidden(m_regular_view, mode != Mode::kRegular);
    lv_obj_set_hidden(m_navigation_view, mode != Mode::kNavigation);

    switch (mode)
    {
    case Mode::kRegular:
        lv_obj_align(m_time_shadow_label, LV_ALIGN_CENTER, 0, kTimeShadowOffset);
        lv_obj_align(m_time_label, LV_ALIGN_CENTER, -kTimeShadowOffset, 0);
        break;
    case Mode::kNavigation:
        lv_obj_align(m_time_shadow_label, LV_ALIGN_TOP_MID, 0, kNavigationTop + kTimeShadowOffset);
        lv_obj_align(m_time_label, LV_ALIGN_TOP_MID, -kTimeShadowOffset, kNavigationTop);
        break;
    }
}

void
ClockScreen::UpdateNavigation()
{
    const auto symbol = m_state.Get<AS::navigation::turn_symbol>();

    lv_obj_set_hidden(m_navigation_call_icon_label, !m_state.Get<AS::call_ongoing>());

    // No symbol (e.g., off route) shows only the street, and the call icon
    const auto known = symbol != TurnSymbol::kNone && symbol < TurnSymbol::kValueCount;
    lv_obj_set_hidden(m_turn_symbol_label, !known);
    lv_obj_set_hidden(m_distance_row, !known);
    if (known)
    {
        const auto icon = kTurnSymbols[std::to_underlying(symbol)];
        if (icon != m_turn_symbol)
        {
            lv_label_set_text_static(m_turn_symbol_label, icon);
            m_turn_symbol = icon;
        }

        const auto [value, unit] =
            DistanceToValueAndUnit(m_state.Get<AS::navigation::distance_to_next>());
        ui::SetText(m_distance_value_label, value.c_str());
        ui::SetText(m_distance_unit_label, unit.c_str());
    }

    // Compared with the last text, since the label's own has dots when cut
    auto street = m_state.Get<AS::navigation::next_street>();
    if (*street != m_street_text)
    {
        lv_label_set_text(m_street_label, street->c_str());
        m_street_text = *street;
    }
}

void
ClockScreen::UpdateWeather(uint32_t utc)
{
    auto weather = m_state.Get<AS::weather>();
    const auto weather_icon =
        weather->valid ? GetWeatherIcon(weather->condition, IsNight(*weather, utc)) : nullptr;

    auto icon = weather_icon;
    if (m_state.Get<AS::gps::enabled>())
    {
        switch (m_state.Get<AS::gps::status>())
        {
        case GpsStatus::kSilent:
            // No data from the GPS at all
            icon = icons_font_symbols::kWrongLocation;
            break;
        case GpsStatus::kPositionValid:
            icon = icons_font_symbols::kLocationOn;
            break;
        case GpsStatus::kNoFix:
        case GpsStatus::kValueCount:
            icon = icons_font_symbols::kNotListedLocation;
            break;
        }
    }

    if (icon && icon != m_status_icon)
    {
        lv_label_set_text_static(m_status_icon_label, icon);
        m_status_icon = icon;
    }
    lv_obj_set_hidden(m_status_icon_label, !icon);

    if (!weather_icon)
    {
        lv_obj_set_hidden(m_weather_description_label, true);
        return;
    }

    // Copied, since the string is a temporary
    float wind_m_per_s = weather->wind_speed * 1000.0f / (60.0f * 60.0f);
    ui::SetText(m_weather_description_label,
                fmt::format("{}°C, {:.1f} m/s", weather->temperature, wind_m_per_s).c_str());
    lv_obj_set_hidden(m_weather_description_label, false);
}

void
ClockScreen::UpdateCalendar(uint32_t utc)
{
    auto calendar = m_state.Get<AS::calendar>();

    // Nothing to tell before there's a calendar and a time
    if (calendar->updated == 0 || utc == 0)
    {
        lv_obj_set_hidden(m_calendar_row, true);
        return;
    }

    const auto timezone = m_state.Get<AS::timezone>();
    const auto event = calendar->NextToday(utc, timezone);

    if (!event)
    {
        lv_obj_set_hidden(m_calendar_row, true);
        return;
    }
    lv_obj_set_hidden(m_calendar_row, false);


    const auto text =
        event->IsOngoing(utc)
            ? fmt::format("Now: {}", event->title)
            : fmt::format("{} {}", ClockToString(event->start, timezone), event->title);

    // Compared with the last text, since the label's own has dots when cut
    if (text != m_calendar_text)
    {
        // Copied, since the string is a temporary
        lv_label_set_text(m_calendar_label, text.c_str());
        m_calendar_text = text;
    }

    const auto box_color = ui::Rgb3Color(event->color);
    if (!lv_color_eq(lv_obj_get_style_bg_color(m_calendar_box, LV_PART_MAIN), box_color))
    {
        lv_obj_set_style_bg_color(m_calendar_box, box_color, LV_PART_MAIN);
    }
}

void
ClockScreen::HandleInput(const hal::IInput::Event& event)
{
    if (event.type == hal::IInput::EventType::kButtonDown && !m_histograms.empty())
    {
        m_histogram_screen = std::make_unique<HourlyHistogramScreen>(
            lv_obj_get_display(m_screen), m_navigator, m_histograms);
        m_navigator.Push(*m_histogram_screen);
    }
}
