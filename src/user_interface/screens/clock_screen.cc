#include "clock_screen.hh"

#include "i_display_properties.hh"
#include "icons_font.h"
#include "icons_font_symbols.hh"
#include "message_font.h"
#include "numbers_font.h"
#include "small_numbers_font.h"
#include "time_string.hh"
#include "ui_colors.hh"
#include "ui_style.hh"
#include "wakeup_histogram_screen.hh"

namespace
{

constexpr auto kSecondsPerDay = 24 * 60 * 60;
constexpr auto kTimeShadowOffset = 1;

// The box in the colour of the next calendar event, left of its text
constexpr auto kCalendarMargin = 4;
constexpr auto kCalendarBoxRadius = 3;
constexpr auto kCalendarBoxGap = 4;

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
                         ApplicationState& state)
    : ScreenBase(display, navigator)
    , m_state(state)
{
    // First, so that it's drawn below the time. The time is moved left by the shadow offset, to
    // keep the shadow off the screen edge
    m_time_shadow_label = ui::CreateLabel(m_screen, &numbers_font, "--:--");
    lv_obj_align(m_time_shadow_label, LV_ALIGN_CENTER, 0, kTimeShadowOffset);

    m_time_label = ui::CreateLabel(m_screen, &numbers_font, "--:--");
    lv_obj_align(m_time_label, LV_ALIGN_CENTER, -kTimeShadowOffset, 0);

    lv_label_set_recolor(m_time_label, true);

    m_date_label = ui::CreateLabel(m_screen, &small_numbers_font, "----------");
    lv_obj_align_to(m_date_label, m_time_label, LV_ALIGN_OUT_BOTTOM_MID, 0, 10);

    // Hidden until there's weather
    m_weather_icon_label = ui::CreateLabel(m_screen, &icons_font);
    lv_obj_align(m_weather_icon_label, LV_ALIGN_TOP_LEFT, 0, 4);
    lv_obj_set_hidden(m_weather_icon_label, true);

    // Right-aligned (grows to the left), vertically centered on the icon
    m_weather_description_label = ui::CreateLabel(m_screen, &message_font);
    lv_obj_align(m_weather_description_label, LV_ALIGN_TOP_RIGHT, -4, 4);
    lv_obj_set_hidden(m_weather_description_label, true);


    m_step_label = ui::CreateLabel(m_screen, &message_font, "132634 steps");
    // Right-aligned (grows to the left), on the line under the weather description
    lv_obj_align(m_step_label, LV_ALIGN_TOP_RIGHT, -4, 4 + lv_font_get_line_height(&message_font));

    // Where the weather is, but centered
    m_call_icon_label = ui::CreateLabel(m_screen, &icons_font, icons_font_symbols::kCall);
    lv_obj_align(m_call_icon_label, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_style_text_color(m_call_icon_label, ui::kGreen, LV_PART_MAIN);
    lv_obj_set_hidden(m_call_icon_label, true);

    // The next calendar event today, at the bottom left: a square box in the event's colour,
    // and the text. Hidden until a calendar has been received
    const auto line_height = lv_font_get_line_height(&message_font);
    const auto box_size = line_height - 4;

    m_calendar_row = ui::CreateContainer(m_screen);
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
                    hal::kDisplayWidth - 2 * kCalendarMargin - box_size - kCalendarBoxGap,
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
    m_wakeup_histogram_screen = nullptr;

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
    const auto call_ongoing = m_state.Get<AS::call_ongoing>();

    lv_obj_set_hidden(m_call_icon_label, !call_ongoing);
    if (call_ongoing)
    {
        lv_obj_set_hidden(m_weather_icon_label, true);
        lv_obj_set_hidden(m_weather_description_label, true);
        lv_obj_set_hidden(m_step_label, true);
    }
    else
    {
        lv_obj_set_hidden(m_step_label, false);
        UpdateWeather(utc);
    }

    UpdateCalendar(utc);

    auto steps = m_state.Get<AS::steps>();
    ui::SetText(m_step_label, fmt::format("{} step{}", steps, steps == 1 ? "" : "s").c_str());

    lv_obj_set_hidden(m_debugger_label, !m_state.Get<AS::debugger_attached>());

    return std::nullopt;
}

void
ClockScreen::UpdateWeather(uint32_t utc)
{
    auto weather = m_state.Get<AS::weather>();
    auto icon =
        weather->valid ? GetWeatherIcon(weather->condition, IsNight(*weather, utc)) : nullptr;

    if (!icon)
    {
        lv_obj_set_hidden(m_weather_icon_label, true);
        lv_obj_set_hidden(m_weather_description_label, true);
        return;
    }

    if (icon != m_weather_icon)
    {
        lv_label_set_text_static(m_weather_icon_label, icon);
        m_weather_icon = icon;
    }
    lv_obj_set_hidden(m_weather_icon_label, false);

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
    if (event.type == hal::IInput::EventType::kButtonDown)
    {
        m_wakeup_histogram_screen =
            std::make_unique<WakeupHistogramScreen>(lv_obj_get_display(m_screen), m_navigator);
        m_navigator.Push(*m_wakeup_histogram_screen);
    }
}
