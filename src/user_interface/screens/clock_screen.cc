#include "clock_screen.hh"

#include "icons_font.h"
#include "icons_font_symbols.hh"
#include "message_font.h"
#include "numbers_font.h"
#include "small_numbers_font.h"
#include "time_string.hh"
#include "ui_style.hh"

namespace
{

constexpr auto kSecondsPerDay = 24 * 60 * 60;
constexpr auto kTimeShadowOffset = 1;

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

ClockScreen::ClockScreen(IScreenNavigator& navigator, ApplicationState& state)
    : ScreenBase(navigator)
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
    lv_obj_set_style_text_color(m_call_icon_label, lv_color_make(0, 255, 0), LV_PART_MAIN);
    lv_obj_set_hidden(m_call_icon_label, true);

    // Temporary: shown while the debugger has enabled debug mode, which uses more power
    m_debugger_label = ui::CreateLabel(m_screen, &message_font, "D");
    lv_obj_align(m_debugger_label, LV_ALIGN_BOTTOM_LEFT, 4, 0);
    lv_obj_set_style_text_color(m_debugger_label, lv_color_make(255, 0, 255), LV_PART_MAIN);
    lv_obj_set_hidden(m_debugger_label, true);
}

std::optional<milliseconds>
ClockScreen::Update()
{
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

        lv_label_set_text(m_time_label, time.c_str());
        // The same width as the time, since the recoloring isn't shown
        lv_label_set_text(m_time_shadow_label, fmt::format("{}:{}", h_m.first, h_m.second).c_str());
        lv_label_set_text(m_date_label,
                          ClockToIsoDateString(utc, m_state.Get<AS::timezone>()).c_str());
    }
    const auto call_ongoing =
        m_state.Get<AS::call_ongoing>() && m_state.Get<AS::bluetooth::connected>();

    lv_obj_set_hidden(m_call_icon_label, !call_ongoing);
    if (call_ongoing)
    {
        lv_obj_set_hidden(m_weather_icon_label, true);
        lv_obj_set_hidden(m_weather_description_label, true);
    }
    else
    {
        UpdateWeather(utc);
    }

    auto steps = m_state.Get<AS::steps>();
    lv_label_set_text(m_step_label, fmt::format("{} step{}", steps, steps == 1 ? "" : "s").c_str());

    lv_obj_set_hidden(m_debugger_label, !m_state.Get<AS::debugger_attached>());

    return std::nullopt;
}

void
ClockScreen::UpdateWeather(uint32_t utc)
{
    auto weather = m_state.Get<AS::weather>();
    auto icon =
        weather->valid ? GetWeatherIcon(weather->condition, IsNight(*weather, utc)) : nullptr;

    m_weather_icon = icon;

    if (!icon)
    {
        lv_obj_set_hidden(m_weather_icon_label, true);
        lv_obj_set_hidden(m_weather_description_label, true);
        return;
    }

    lv_label_set_text_static(m_weather_icon_label, icon);
    lv_obj_set_hidden(m_weather_icon_label, false);

    // Copied, since the string is a temporary
    float wind_m_per_s = weather->wind_speed * 1000.0f / (60.0f * 60.0f);
    lv_label_set_text(m_weather_description_label,
                      fmt::format("{}°C, {:.1f} m/s", weather->temperature, wind_m_per_s).c_str());
    lv_obj_set_hidden(m_weather_description_label, false);
}

void
ClockScreen::HandleInput(const hal::IInput::Event& event [[maybe_unused]])
{
}
