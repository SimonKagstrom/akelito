#pragma once

#include "application_state.hh"
#include "hal/i_ota_updater.hh"
#include "screen_base.hh"

/**
 * Accepts firmware updates when shown. What to do until the upload has started, and then the
 * progress. For now only left by resetting the watch, which the update does
 */
class UpdateScreen final : public ScreenBase
{
public:
    /// @param ota_updater for the instructions
    UpdateScreen(lv_display_t* display,
                 IScreenNavigator& navigator,
                 ApplicationState& state,
                 hal::IOtaUpdater& ota_updater);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;
    void OnActivation() final;

    ApplicationState& m_state;
    hal::IOtaUpdater& m_ota_updater;

    std::string m_instructions;
    lv_obj_t* m_label {nullptr};
};
