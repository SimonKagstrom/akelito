#include "ui_display.hh"

#include <algorithm>
#include <cstdlib>

namespace
{

// The rows of [y, end) which are within [top, bottom)
void
InvalidateRowsWithin(lv_display_t* display, int32_t y, int32_t end, int32_t top, int32_t bottom)
{
    y = std::max(y, top);
    end = std::min(end, bottom);

    if (end > y)
    {
        ui::InvalidateRows(display, y, end - y);
    }
}

} // namespace

lv_display_t*
ui::CreateRowDisplay(hal::IRowDisplay& display,
                     std::span<uint16_t> draw_buffer,
                     int32_t width,
                     int32_t height)
{
    auto lvgl_display = lv_display_create(width, height);

    lv_display_set_user_data(lvgl_display, &display);
    lv_display_set_buffers(lvgl_display,
                           draw_buffer.data(),
                           nullptr,
                           draw_buffer.size_bytes(),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);

    // The display is written in full rows, so widen all invalidated areas
    lv_display_add_event_cb(
        lvgl_display,
        [](lv_event_t* e) {
            auto area = lv_event_get_invalidated_area(e);
            auto d = static_cast<lv_display_t*>(lv_event_get_user_data(e));

            area->x1 = 0;
            area->x2 = lv_display_get_horizontal_resolution(d) - 1;
        },
        LV_EVENT_INVALIDATE_AREA,
        lvgl_display);

    lv_display_set_flush_cb(
        lvgl_display, [](lv_display_t* lvgl_display, const lv_area_t* area, uint8_t* px_map) {
            GetRowDisplay(lvgl_display)
                .WriteRgb565Rows(
                    area->y1, lv_area_get_height(area), reinterpret_cast<const uint16_t*>(px_map));
            lv_display_flush_ready(lvgl_display);
        });

    return lvgl_display;
}

hal::IRowDisplay&
ui::GetRowDisplay(lv_display_t* display)
{
    return *static_cast<hal::IRowDisplay*>(lv_display_get_user_data(display));
}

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

void
ui::ScrollToY(lv_obj_t* obj, int32_t y)
{
    auto display = lv_obj_get_display(obj);

    // Pending redraws are at their place on the display, so they would be moved with the rows
    lv_refr_now(display);

    const auto old_y = lv_obj_get_scroll_y(obj);
    lv_display_enable_invalidation(display, false);
    lv_obj_scroll_to_y(obj, y, LV_ANIM_OFF);
    lv_display_enable_invalidation(display, true);

    // The content moves up when scrolled down
    const auto distance = lv_obj_get_scroll_y(obj) - old_y;
    if (distance == 0)
    {
        return;
    }

    // The rows of the object on the display, and those which stay visible
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    const auto top = std::max<int32_t>(area.y1, 0);
    const auto bottom = std::min<int32_t>(area.y2 + 1, lv_display_get_vertical_resolution(display));
    const auto kept = bottom - top - std::abs(distance);

    if (kept <= 0)
    {
        InvalidateRowsWithin(display, top, bottom, top, bottom);
        return;
    }

    if (distance > 0)
    {
        GetRowDisplay(display).ShiftRows(top + distance, kept, -distance);
        InvalidateRows(display, bottom - distance, distance);
    }
    else
    {
        GetRowDisplay(display).ShiftRows(top, kept, -distance);
        InvalidateRows(display, top, -distance);
    }

    // Objects on the top layer were moved with the rows, so redraw both where they are and where
    // they were moved to
    auto top_layer = lv_display_get_layer_top(display);
    for (auto i = 0u; i < lv_obj_get_child_count(top_layer); ++i)
    {
        auto child = lv_obj_get_child(top_layer, i);

        if (lv_obj_is_visible(child))
        {
            lv_obj_get_coords(child, &area);
            InvalidateRowsWithin(display, area.y1, area.y2 + 1, top, bottom);
            InvalidateRowsWithin(display, area.y1 - distance, area.y2 + 1 - distance, top, bottom);
        }
    }
}
