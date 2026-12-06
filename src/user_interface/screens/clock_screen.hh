#pragma once

#include "application_state.hh"
#include "screen_base.hh"

// The watch face, and the home screen
class ClockScreen final : public ScreenBase
{
public:
    explicit ClockScreen(IScreenNavigator& navigator, ApplicationState& state);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    ApplicationState& m_state;

    // Temporary
    lv_obj_t* m_time_label {nullptr};
    lv_obj_t* m_date_label {nullptr};
};
