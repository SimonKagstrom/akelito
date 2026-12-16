#pragma once

#include "application_state.hh"
#include "screen_base.hh"

#include <memory>
#include <string>

class WakeupHistogramScreen;

// The watch face, and the home screen
class ClockScreen final : public ScreenBase
{
public:
    ClockScreen(lv_display_t* display, IScreenNavigator& navigator, ApplicationState& state);

    ~ClockScreen() override;

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    void UpdateWeather(uint32_t utc);
    void UpdateCalendar(uint32_t utc);

    ApplicationState& m_state;
    // Temporary: shown with the button, and only exists while shown
    std::unique_ptr<WakeupHistogramScreen> m_wakeup_histogram_screen;

    // Temporary
    // Behind the time, offset down-right, as a white shadow
    lv_obj_t* m_time_shadow_label {nullptr};
    lv_obj_t* m_time_label {nullptr};
    lv_obj_t* m_date_label {nullptr};
    lv_obj_t* m_debugger_label {nullptr};
    lv_obj_t* m_weather_icon_label {nullptr};
    lv_obj_t* m_weather_description_label {nullptr};
    lv_obj_t* m_step_label {nullptr};
    // The box and label, centered together
    lv_obj_t* m_calendar_row {nullptr};
    lv_obj_t* m_calendar_box {nullptr};
    lv_obj_t* m_calendar_label {nullptr};
    // Replaces the weather during calls
    lv_obj_t* m_call_icon_label {nullptr};

    // The shown icon and calendar text, to only redraw on changes
    const char* m_weather_icon {nullptr};
    std::string m_calendar_text;
};
