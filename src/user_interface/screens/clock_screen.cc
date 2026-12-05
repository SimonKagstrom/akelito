#include "clock_screen.hh"

#include "numbers_font.h"
#include "ui_style.hh"

#include "time_string.hh"

ClockScreen::ClockScreen(IScreenNavigator& navigator, ApplicationState& state)
    : ScreenBase(navigator)
    , m_state(state)
{
    m_time_label = ui::CreateLabel(m_screen, &numbers_font, "15:35");
    lv_obj_align(m_time_label, LV_ALIGN_CENTER, 0, 0);
}

std::optional<milliseconds>
ClockScreen::Update()
{
    auto time = SecondsToString(m_state.Get<AS::clock>());
    lv_label_set_text(m_time_label, time.c_str());
    return std::nullopt;
}

void
ClockScreen::HandleInput(const hal::IInput::Event& event [[maybe_unused]])
{
}
