#include "clock_screen.hh"

#include "numbers_font.h"
#include "small_numbers_font.h"
#include "time_string.hh"
#include "ui_style.hh"

ClockScreen::ClockScreen(IScreenNavigator& navigator, ApplicationState& state)
    : ScreenBase(navigator)
    , m_state(state)
{
    m_time_label = ui::CreateLabel(m_screen, &numbers_font, "--:--");
    lv_obj_align(m_time_label, LV_ALIGN_CENTER, 0, 0);

    lv_label_set_recolor(m_time_label, true);

    m_date_label = ui::CreateLabel(m_screen, &small_numbers_font, "----------");
    lv_obj_align_to(m_date_label, m_time_label, LV_ALIGN_OUT_BOTTOM_MID, 0, 10);
}

std::optional<milliseconds>
ClockScreen::Update()
{
    // Zero until a time has been received
    if (auto utc = m_state.Get<AS::clock>(); utc != 0)
    {
        auto h_m = ClockToHoursMinutesString(utc, m_state.Get<AS::timezone>());
        auto time = fmt::format("#{} {}#:#{} {}#", "00ff00", h_m.first, "00ff00", h_m.second);

        lv_label_set_text(m_time_label, time.c_str());
        lv_label_set_text(m_date_label,
                          ClockToIsoDateString(utc, m_state.Get<AS::timezone>()).c_str());
    }

    return std::nullopt;
}

void
ClockScreen::HandleInput(const hal::IInput::Event& event [[maybe_unused]])
{
}
