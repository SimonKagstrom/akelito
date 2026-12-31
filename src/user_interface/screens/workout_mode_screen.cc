#include "workout_mode_screen.hh"

#include "icons_font_symbols.hh"
#include "ui_colors.hh"

using namespace icons_font_symbols;

// The pause button of the GPS screen is at the cancel button, so that a double-tap on a mode doesn't
// pause the workout
WorkoutModeScreen::WorkoutModeScreen(lv_display_t* display,
                                     IScreenNavigator& navigator,
                                     os::TimerManager& timer_manager,
                                     ApplicationState& state)
    : ButtonGridScreen(
          display,
          navigator,
          state,
          ui::kBlack,
          {{
              {kDirectionsRun, ui::kGreen, [this]() { StartWorkout(WorkoutMode::kRunning); }},
              {kDirectionsBike, ui::kGreen, [this]() { StartWorkout(WorkoutMode::kCycling); }},
              {kClose, ui::kRed, [this]() { m_navigator.Pop(); }},
              {kRawOn, ui::kGreen, [this]() { StartWorkout(WorkoutMode::kRaw); }},
          }})
    , m_timer_manager(timer_manager)
{
}

void
WorkoutModeScreen::HandleInput(const hal::IInput::Event& event)
{
    RestartInactivityTimer();
    ButtonGridScreen::HandleInput(event);
}

void
WorkoutModeScreen::OnActivation()
{
    RestartInactivityTimer();
}

void
WorkoutModeScreen::OnDeactivation()
{
    m_inactivity_timer = nullptr;
    ButtonGridScreen::OnDeactivation();
}

void
WorkoutModeScreen::StartWorkout(WorkoutMode mode)
{
    // The mode first, since it's read when the workout starts
    m_state.Set<AS::workout::mode>(mode);
    m_state.Set<AS::workout::control>(WorkoutControl::kRunning);
    m_navigator.Pop();
}

void
WorkoutModeScreen::RestartInactivityTimer()
{
    m_inactivity_timer = m_timer_manager.StartTimer(kInactivityTimeout, [this]() {
        // On top, since it's stopped otherwise
        m_navigator.Pop();

        return std::nullopt;
    });
}
