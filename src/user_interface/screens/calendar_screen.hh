#pragma once

#include "application_state.hh"
#include "calendar_lines.hh"
#include "screen_base.hh"

#include <vector>

/** The upcoming calendar events, one line for the time and one for the title */
class CalendarScreen final : public ScreenBase
{
public:
    CalendarScreen(lv_display_t* display, IScreenNavigator& navigator, ApplicationState& state);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    ApplicationState& m_state;
    // The lines, top to bottom. Lines below the screen are cut off
    lv_obj_t* m_list {nullptr};

    // The shown lines, to only recreate them on changes
    std::vector<CalendarLine> m_lines;
};
