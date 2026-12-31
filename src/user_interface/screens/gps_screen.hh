#pragma once

#include "application_state.hh"
#include "screen_base.hh"
#include "timer_manager.hh"
#include "touch_tracker.hh"
#include "track_view.hh"

#include <cstdint>
#include <functional>
#include <optional>

/**
 * Turns on the GPS, and controls a workout: the time of day at the top, the GPS status until there's
 * a fix, the time and distance during a workout, and one or two buttons at the bottom. The track is
 * shown beside the button while the workout is running. If the screen is also locked, the pace and
 * steps replace the button.
 *
 * While cycling, the current speed takes the place of the distance, which then replaces the pace and
 * steps.
 *
 * Only sets AS::gps::enabled and AS::workout::control (but doesn't start workouts). What's shown follows the application state,
 * since the screen is recreated when switching between the home screens.
 */
class GpsScreen final : public ScreenBase
{
public:
    /// @param on_start called when the button to start a workout is pressed. Not when resuming one
    GpsScreen(lv_display_t* display,
              IScreenNavigator& navigator,
              os::TimerManager& timer_manager,
              ApplicationState& state,
              std::function<void()> on_start);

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
        kStart,
        kResume,
        kPause,
        kStop,
    };

    struct Button
    {
        lv_obj_t* container {nullptr};
        lv_obj_t* icon {nullptr};
        Action action {Action::kEnableGps};
    };

    // A value with an icon before it, and a small unit after it
    struct ValueRow
    {
        lv_obj_t* container {nullptr};
        lv_obj_t* icon {nullptr};
        lv_obj_t* value {nullptr};
        lv_obj_t* unit {nullptr};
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
    static ValueRow CreateValueRow(lv_obj_t* parent, const lv_font_t& font);
    static void
    SetValueRow(const ValueRow& row, const char* icon, const char* value, const char* unit);
    Button CreateButton();
    void SetButton(Button& button, Action action, lv_align_t align);
    // The visible button at the position, or nullptr
    const Button* ButtonAt(int x, int y) const;

    os::TimerManager& m_timer_manager;
    ApplicationState& m_state;
    const std::function<void()> m_on_start;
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
    // Hidden outside workouts
    lv_obj_t* m_stats {nullptr};
    lv_obj_t* m_time_label {nullptr};
    // The distance, or the speed while cycling
    ValueRow m_distance_row;
    // Shown instead of the pause button while locked
    lv_obj_t* m_details {nullptr};
    // The pace, or the distance when cycling
    ValueRow m_pace_row;
    ValueRow m_steps_row;
    // Only shown when running, since the stop button is in the same place
    TrackView m_track_view;

    Button m_main_button;
    // Only shown when paused
    Button m_stop_button;
};
