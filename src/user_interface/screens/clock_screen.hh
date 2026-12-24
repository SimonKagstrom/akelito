#pragma once

#include "application_state.hh"
#include "debug_histogram.hh"
#include "screen_base.hh"

#include <memory>
#include <span>
#include <string>

class HourlyHistogramScreen;

// The watch face, and the home screen
class ClockScreen final : public ScreenBase
{
public:
    /// @param histograms shown with the button, if any
    ClockScreen(lv_display_t* display,
                IScreenNavigator& navigator,
                ApplicationState& state,
                std::span<const DebugHistogram> histograms);

    ~ClockScreen() override;

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    // Also the GPS icon, which replaces that of the weather
    void UpdateWeather(uint32_t utc);
    void UpdateCalendar(uint32_t utc);
    void UpdateNavigation();

    enum class Mode : uint8_t
    {
        kRegular,
        // The time at the top, and the next turn below it
        kNavigation,
    };

    // Show the view for the mode, and move the time to its place
    void SetMode(Mode mode);

    ApplicationState& m_state;
    // Temporary: shown with the button, and the screen only exists while shown
    std::span<const DebugHistogram> m_histograms;
    std::unique_ptr<HourlyHistogramScreen> m_histogram_screen;

    // Temporary
    // Behind the time, offset down-right, as a white shadow
    lv_obj_t* m_time_shadow_label {nullptr};
    lv_obj_t* m_time_label {nullptr};

    // Full screen, one of them is shown. The time is in neither, and moves between the modes
    lv_obj_t* m_regular_view {nullptr};
    lv_obj_t* m_navigation_view {nullptr};

    // In the navigation view. The symbol and the distance on a row, and the street below. The
    // call icon is above the distance
    lv_obj_t* m_turn_row {nullptr};
    lv_obj_t* m_turn_symbol_label {nullptr};
    lv_obj_t* m_navigation_call_icon_label {nullptr};
    lv_obj_t* m_distance_row {nullptr};
    lv_obj_t* m_distance_value_label {nullptr};
    lv_obj_t* m_distance_unit_label {nullptr};
    lv_obj_t* m_street_label {nullptr};

    // In the regular view
    lv_obj_t* m_date_label {nullptr};
    lv_obj_t* m_debugger_label {nullptr};
    // The weather, or the GPS status while it's enabled
    lv_obj_t* m_status_icon_label {nullptr};
    lv_obj_t* m_weather_description_label {nullptr};
    lv_obj_t* m_step_label {nullptr};
    // The box and label, centered together
    lv_obj_t* m_calendar_row {nullptr};
    lv_obj_t* m_calendar_box {nullptr};
    lv_obj_t* m_calendar_label {nullptr};
    // Replaces the weather during calls
    lv_obj_t* m_call_icon_label {nullptr};

    // The shown icons and texts, to only redraw on changes
    const char* m_status_icon {nullptr};
    const char* m_turn_symbol {nullptr};
    std::string m_calendar_text;
    std::string m_street_text;

    Mode m_mode {Mode::kRegular};
};
