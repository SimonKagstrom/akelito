#pragma once

#include "dismissible_screen.hh"
#include "hal/i_ota_updater.hh"

/**
 * Shown while firmware updates are accepted, i.e., while AS::ota::active is set. What to do until
 * the upload has started, and then the progress.
 *
 * Dragging the bar out clears AS::ota::active, but not once the progress is shown.
 */
class UpdateScreen final : public DismissibleScreen
{
public:
    /// @param ota_updater for the instructions
    UpdateScreen(lv_display_t* display,
                 IScreenNavigator& navigator,
                 os::TimerManager& timer_manager,
                 ApplicationState& state,
                 hal::IOtaUpdater& ota_updater);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;
    void OnActivation() final;
    void OnDismissed() final;

    hal::IOtaUpdater& m_ota_updater;

    lv_obj_t* m_progress_label {nullptr};
    // Instead of the instructions
    bool m_shows_progress {false};
};
