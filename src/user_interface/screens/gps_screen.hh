#pragma once

#include "application_state.hh"
#include "screen_base.hh"
#include "touch_tracker.hh"

#include <cstdint>
#include <optional>

/**
 * Turns on the GPS, and controls a workout: the time of day at the top, the distance, time and pace
 * during a workout, and one or two buttons at the bottom.
 *
 * Only sets AS::gps::enabled and AS::workout::state. What's shown follows the application state,
 * since the screen is recreated when switching between the home screens.
 */
class GpsScreen final : public ScreenBase
{
public:
    GpsScreen(lv_display_t* display, IScreenNavigator& navigator, ApplicationState& state);

private:
    enum class Mode : uint8_t
    {
        // The GPS is off
        kOff,
        // Waiting for a fix. The button turns the GPS off again
        kSearching,
        // Has a fix, so a workout can be started
        kReady,
        kRunning,
        kPaused,
    };

    enum class Action : uint8_t
    {
        kEnableGps,
        kDisableGps,
        // Start or resume
        kPlay,
        kPause,
        kStop,
    };

    struct Button
    {
        lv_obj_t* container {nullptr};
        lv_obj_t* icon {nullptr};
        Action action {Action::kEnableGps};
    };

    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    Mode GetMode() const;
    void SetMode(Mode mode);
    // By their actions, or all the same while locked
    void SetButtonColors(bool locked);
    static lv_color_t GetColor(Action action);
    void UpdateStats();
    void PerformAction(Action action);

    Button CreateButton();
    void SetButton(Button& button, Action action, lv_align_t align);
    // The visible button at the position, or nullptr
    const Button* ButtonAt(int x, int y) const;

    ApplicationState& m_state;
    // What's shown
    std::optional<Mode> m_mode;
    std::optional<bool> m_locked;
    TouchTracker m_touch_tracker;

    // The time, or the call icon during calls
    lv_obj_t* m_clock_label {nullptr};
    // The workout values, hidden outside workouts
    lv_obj_t* m_stats {nullptr};
    lv_obj_t* m_distance_label {nullptr};
    lv_obj_t* m_distance_unit_label {nullptr};
    lv_obj_t* m_time_label {nullptr};
    lv_obj_t* m_pace_label {nullptr};

    Button m_main_button;
    // Only shown when paused
    Button m_stop_button;
};
