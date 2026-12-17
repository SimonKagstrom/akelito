#pragma once

#include "application_state.hh"
#include "calendar_lines.hh"
#include "drag_scroller.hh"
#include "screen_base.hh"

#include <vector>

/**
 * The upcoming calendar events, one line for the time and one for the title. Scrolled by dragging
 * up/down
 */
class CalendarScreen final : public ScreenBase
{
public:
    CalendarScreen(lv_display_t* display, IScreenNavigator& navigator, ApplicationState& state);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    ApplicationState& m_state;
    DragScroller m_drag_scroller;
    // The lines, top to bottom, scrolled
    lv_obj_t* m_list {nullptr};

    // The shown lines, to only recreate them on changes
    std::vector<CalendarLine> m_lines;
};
