#include "ui_display.hh"

lv_obj_t*
ui::CreateScreen(lv_display_t* display)
{
    // LVGL creates screens on the default display, and has no way to pass another one
    auto previous = lv_display_get_default();

    lv_display_set_default(display);
    auto screen = lv_obj_create(nullptr);
    lv_display_set_default(previous);

    return screen;
}

void
ui::SetRedrawEnabled(lv_display_t* display, bool enabled)
{
    // LVGL counts the calls, so only pass on changes
    if (lv_display_is_invalidation_enabled(display) != enabled)
    {
        lv_display_enable_invalidation(display, enabled);
    }
}

void
ui::InvalidateRows(lv_display_t* display, int32_t y, int32_t height)
{
    if (height == 0)
    {
        return;
    }

    // The end is inclusive
    const lv_area_t area {.x1 = 0,
                          .y1 = y,
                          .x2 = lv_display_get_horizontal_resolution(display) - 1,
                          .y2 = y + height - 1};

    lv_obj_invalidate_area(lv_display_get_screen_active(display), &area);
}
