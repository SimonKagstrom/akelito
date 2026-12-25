#pragma once

#include "application_state.hh"

#include <lvgl.h>

namespace ui
{

/**
 * @brief Show the time of day, the call icon during calls, or "--:--" until there's a time
 *
 * @param label a label with the small_numbers_font
 */
void UpdateClockLabel(lv_obj_t* label, ApplicationState& state);

} // namespace ui
