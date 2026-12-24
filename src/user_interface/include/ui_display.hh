#pragma once

#include "hal/i_row_display.hh"
#include "i_display_properties.hh"

#include <cstdint>
#include <lvgl.h>
#include <span>

// Helpers for multiple LVGL displays. Use from the UI thread
namespace ui
{

/**
 * @brief An LVGL display which draws full rows on a row display. Flipping is left to the caller
 *
 * @param draw_buffer where LVGL renders, a number of full rows. Aligned to LV_DRAW_BUF_ALIGN
 */
lv_display_t* CreateRowDisplay(hal::IRowDisplay& display,
                               std::span<uint16_t> draw_buffer,
                               int32_t width = hal::GetDisplayExtents().width,
                               int32_t height = hal::GetDisplayExtents().height);

/** @brief The row display of a display from CreateRowDisplay() */
hal::IRowDisplay& GetRowDisplay(lv_display_t* display);

/** @brief Create an LVGL screen on a display. LVGL can't move it to another one later */
lv_obj_t* CreateScreen(lv_display_t* display);

/** @brief Redraw full rows on the next refresh. Does nothing if the height is 0 */
void InvalidateRows(lv_display_t* display, int32_t y, int32_t height);

/**
 * @brief Scroll vertically without animation, like lv_obj_scroll_to_y(), but move the rows which
 * stay visible instead of redrawing them. Only the revealed rows are redrawn.
 *
 * Nothing but @a obj and its children may be drawn on its rows, except for objects on the top
 * layer, and its background must be the same on all rows. On a display from CreateRowDisplay()
 */
void ScrollToY(lv_obj_t* obj, int32_t y);

} // namespace ui
