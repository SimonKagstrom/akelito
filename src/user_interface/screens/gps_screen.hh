#pragma once

#include "application_state.hh"
#include "screen_base.hh"
#include "timer_manager.hh"
#include "touch_tracker.hh"
#include "track_view.hh"

#include <cstdint>
#include <optional>

/**
 * Turns on the GPS, and controls a workout: the time of day at the top, the GPS status until there's
 * a fix, the time and distance during a workout, and one or two buttons at the bottom. The track is
 * shown beside the button while the workout is running. If the screen is also locked, the pace and
 * steps replace the button.
 *
 * Only sets AS::gps::enabled and AS::workout::control. What's shown follows the application state,
 * since the screen is recreated when switching between the home screens.
 */
class GpsScreen final : public ScreenBase
{
public:
    GpsScreen(lv_display_t* display,
              IScreenNavigator& navigator,
              os::TimerManager& timer_manager,
              ApplicationState& state);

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
    void OnDeactivation() final;

    Mode GetMode() const;
    void SetMode(Mode mode, bool locked);
    // "Searching", with a dot more each time
    void StartSearchingAnimation();
    void ShowSearching();
    // By their actions, or all the same while locked
    void SetButtonColors(bool locked);
    static lv_color_t GetColor(Action action);
    void UpdateStats();
    void PerformAction(Action action);

    // The GPS status, for kDisableGps
    const char* GetIcon(Action action) const;
    // For values below each other, spread out
    lv_obj_t* CreateLines(int32_t top, int32_t height);
    Button CreateButton();
    void SetButton(Button& button, Action action, lv_align_t align);
    // The visible button at the position, or nullptr
    const Button* ButtonAt(int x, int y) const;

    os::TimerManager& m_timer_manager;
    ApplicationState& m_state;
    // What's shown
    std::optional<Mode> m_mode;
    std::optional<bool> m_locked;
    TouchTracker m_touch_tracker;
    // When the main button got another action, which ignores taps for a while
    std::optional<milliseconds> m_main_action_changed_at;

    // Only while searching
    os::TimerHandle m_searching_timer;
    uint8_t m_searching_dots {0};

    // The time, or the call icon during calls
    lv_obj_t* m_clock_label {nullptr};
    // Hidden once there's a fix, and during workouts
    lv_obj_t* m_gps_status_label {nullptr};
    // The time and distance, hidden outside workouts
    lv_obj_t* m_stats {nullptr};
    lv_obj_t* m_time_label {nullptr};
    lv_obj_t* m_distance_label {nullptr};
    lv_obj_t* m_distance_unit_label {nullptr};
    // The pace and steps, shown instead of the pause button while locked
    lv_obj_t* m_details {nullptr};
    lv_obj_t* m_pace_label {nullptr};
    lv_obj_t* m_steps_label {nullptr};
    // Only shown when running, since the stop button is in the same place
    TrackView m_track_view;

    Button m_main_button;
    // Only shown when paused
    Button m_stop_button;
};
