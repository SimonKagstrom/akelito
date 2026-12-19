#include "indicators.hh"

#include "ui_colors.hh"
#include "ui_style.hh"

namespace
{

// With the border, which makes it visible on any background
constexpr auto kDotSize = 7;

lv_obj_t*
CreateDot(lv_obj_t* parent, lv_color_t color, lv_align_t align)
{
    auto dot = ui::CreatePane(parent, LV_RADIUS_CIRCLE);

    lv_obj_set_size(dot, kDotSize, kDotSize);
    lv_obj_set_style_bg_color(dot, color, LV_PART_MAIN);
    lv_obj_set_style_border_color(dot, ui::kBlack, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot, 1, LV_PART_MAIN);
    lv_obj_align(dot, align, 0, 0);
    lv_obj_set_hidden(dot, true);

    return dot;
}

} // namespace

Indicators::Indicators(lv_display_t* display, ApplicationState& state)
    : m_state(state)
{
    auto top_layer = lv_display_get_layer_top(display);

    // In the top corners, out of the way of scrolled content
    m_locked_dot = CreateDot(top_layer, ui::kWhite, LV_ALIGN_TOP_LEFT);
    m_bluetooth_dot = CreateDot(top_layer, ui::kRed, LV_ALIGN_TOP_RIGHT);
}

Indicators::~Indicators()
{
    lv_obj_delete(m_bluetooth_dot);
    lv_obj_delete(m_locked_dot);
}

void
Indicators::Update()
{
    lv_obj_set_hidden(m_bluetooth_dot, m_state.Get<AS::bluetooth::connected>());
    lv_obj_set_hidden(m_locked_dot, !m_state.Get<AS::screen_locked>());
}
