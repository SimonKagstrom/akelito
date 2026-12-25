#include "clock_label.hh"

#include "small_numbers_font_symbols.hh"
#include "time_string.hh"
#include "ui_style.hh"

void
ui::UpdateClockLabel(lv_obj_t* label, ApplicationState& state)
{
    if (state.Get<AS::call_ongoing>())
    {
        // In the same font as the time
        SetText(label, small_numbers_font_symbols::kCall);
    }
    // Zero until a time has been received
    else if (auto utc = state.Get<AS::clock>(); utc != 0)
    {
        SetText(label, ClockToString(utc, state.Get<AS::timezone>()).c_str());
    }
    else
    {
        SetText(label, "--:--");
    }
}
