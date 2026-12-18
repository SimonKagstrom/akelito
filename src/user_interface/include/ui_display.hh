#pragma once

#include <cstdint>
#include <lvgl.h>

// Helpers for multiple LVGL displays. Use from the UI thread
namespace ui
{

/** @brief Create an LVGL screen on a display. LVGL can't move it to another one later */
lv_obj_t* CreateScreen(lv_display_t* display);

/** @brief Redraw full rows on the next refresh. Does nothing if the height is 0 */
void InvalidateRows(lv_display_t* display, int32_t y, int32_t height);

} // namespace ui
