#pragma once

#include "button_grid_screen.hh"
#include "timer_manager.hh"

/**
 * Starts a workout in the selected AS::workout::mode, with a button for each of them.
 *
 * Closed after that, by the cancel button, or after a while without input.
 */
class WorkoutModeScreen final : public ButtonGridScreen
{
public:
    static constexpr auto kInactivityTimeout = 10s;

    WorkoutModeScreen(lv_display_t* display,
                      IScreenNavigator& navigator,
                      os::TimerManager& timer_manager,
                      ApplicationState& state);

private:
    void HandleInput(const hal::IInput::Event& event) final;
    void OnActivation() final;
    void OnDeactivation() final;

    void StartWorkout(WorkoutMode mode);
    void RestartInactivityTimer();

    os::TimerManager& m_timer_manager;
    // Only while shown
    os::TimerHandle m_inactivity_timer;
};
