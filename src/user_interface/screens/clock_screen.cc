#include "clock_screen.hh"

#include "numbers_font.h"
#include "time_string.hh"
#include "ui_style.hh"

ClockScreen::ClockScreen(IScreenNavigator& navigator, ApplicationState& state)
    : ScreenBase(navigator)
    , m_state(state)
{
    m_time_label = ui::CreateLabel(m_screen, &numbers_font, "--:--");
    lv_obj_align(m_time_label, LV_ALIGN_CENTER, 0, 0);
}

std::optional<milliseconds>
ClockScreen::Update()
{
    // Zero until a time has been received
    if (auto utc = m_state.Get<AS::clock>(); utc != 0)
    {
        auto time = ClockToString(utc, m_state.Get<AS::timezone>());

        lv_label_set_text(m_time_label, time.c_str());
    }

    return std::nullopt;
}

void
ClockScreen::HandleInput(const hal::IInput::Event& event [[maybe_unused]])
{
}
