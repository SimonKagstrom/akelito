#include "ui_style.hh"

#include "debug_assert.hh"
#include "ui_colors.hh"
#include "ui_display.hh"

#include <cstring>

namespace
{

struct Styles
{
    Styles()
    {
        lv_style_init(&pane);
        lv_style_set_bg_color(&pane, ui::kBlack);
        lv_style_set_bg_opa(&pane, LV_OPA_COVER);
        lv_style_set_border_width(&pane, 0);

        lv_style_init(&label);
        lv_style_set_text_color(&label, ui::kWhite);

        lv_style_init(&screen);
        lv_style_set_bg_color(&screen, ui::kBlack);
    }

    lv_style_t pane;
    lv_style_t label;
    lv_style_t screen;
};

const Styles&
GetStyles()
{
    // On first use, i.e., after lv_init()
    static const Styles styles;

    return styles;
}

} // namespace

lv_obj_t*
ui::CreatePane(lv_obj_t* parent, int32_t radius)
{
    auto obj = lv_obj_create(parent);

    lv_obj_add_style(obj, &GetStyles().pane, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, radius, LV_PART_MAIN);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);

    return obj;
}

lv_obj_t*
ui::CreateContainer(lv_obj_t* parent)
{
    auto obj = lv_obj_create(parent);

    lv_obj_remove_style_all(obj);

    return obj;
}

lv_obj_t*
ui::CreateLabel(lv_obj_t* parent, const lv_font_t* font, const char* text)
{
    auto label = lv_label_create(parent);

    lv_obj_add_style(label, &GetStyles().label, LV_PART_MAIN);
    if (font)
    {
        lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    }
    lv_label_set_text(label, text);

    return label;
}

void
ui::SetText(lv_obj_t* label, const char* text)
{
    debug_assert(lv_label_get_long_mode(label) != LV_LABEL_LONG_MODE_DOTS);

    if (std::strcmp(lv_label_get_text(label), text) != 0)
    {
        lv_label_set_text(label, text);
    }
}

void
ui::DragScroll(lv_obj_t* obj, DragScroller& scroller, const hal::IInput::Event& event)
{
    const auto scroll = lv_obj_get_scroll_y(obj);
    const auto y = scroller.OnInput(event, scroll, scroll + lv_obj_get_scroll_bottom(obj));

    if (y && *y != scroll)
    {
        ScrollToY(obj, *y);
    }
}

bool
ui::IsAt(lv_obj_t* obj, int x, int y)
{
    if (lv_obj_is_hidden(obj))
    {
        return false;
    }

    // The layout might not be updated since the object was moved
    lv_obj_update_layout(obj);

    lv_area_t area;
    lv_obj_get_coords(obj, &area);

    return x >= area.x1 && x <= area.x2 && y >= area.y1 && y <= area.y2;
}

void
ui::StyleScreen(lv_obj_t* screen)
{
    lv_obj_add_style(screen, &GetStyles().screen, LV_PART_MAIN);
    lv_obj_set_scrollable(screen, false);
}
