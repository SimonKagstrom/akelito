#include "indicators.hh"

#include "ui_colors.hh"
#include "ui_style.hh"

namespace
{

// With the border
constexpr auto kDotSize = 6;

// Only when changed, since setting the style redraws the dot
void
SetColors(lv_obj_t* dot, lv_color_t color, lv_color_t border_color)
{
    if (!lv_color_eq(lv_obj_get_style_bg_color(dot, LV_PART_MAIN), color))
    {
        lv_obj_set_style_bg_color(dot, color, LV_PART_MAIN);
    }
    if (!lv_color_eq(lv_obj_get_style_border_color(dot, LV_PART_MAIN), border_color))
    {
        lv_obj_set_style_border_color(dot, border_color, LV_PART_MAIN);
    }
}

lv_obj_t*
CreateDot(lv_obj_t* parent, lv_color_t color, lv_align_t align)
{
    auto dot = ui::CreatePane(parent, LV_RADIUS_CIRCLE);

    lv_obj_set_size(dot, kDotSize, kDotSize);
    SetColors(dot, color, color);
    lv_obj_set_style_border_width(dot, 1, LV_PART_MAIN);
    lv_obj_align(dot, align, 0, 0);
    lv_obj_set_hidden(dot, true);

    return dot;
}

} // namespace

Indicators::Indicators(lv_display_t* display, ApplicationState& state)
    : m_state(state)
    , m_display(display)
{
    auto top_layer = lv_display_get_layer_top(display);

    // At the top, out of the way of scrolled content
    m_locked_dot = CreateDot(top_layer, ui::kWhite, LV_ALIGN_TOP_LEFT);
    m_unverified_dot = CreateDot(top_layer, ui::kWhite, LV_ALIGN_TOP_MID);
    m_bluetooth_dot = CreateDot(top_layer, ui::kRed, LV_ALIGN_TOP_RIGHT);
}

Indicators::~Indicators()
{
    lv_obj_delete(m_bluetooth_dot);
    lv_obj_delete(m_unverified_dot);
    lv_obj_delete(m_locked_dot);
}

void
Indicators::Update()
{
    const auto background =
        lv_obj_get_style_bg_color(lv_display_get_screen_active(m_display), LV_PART_MAIN);
    // Same as IsLight(): green, cyan, yellow and white
    const auto visible_color = background.green != 0 ? ui::kBlack : ui::kWhite;
    const auto locked_color =
        m_state.Get<AS::screen_touch_unlock_armed>() ? ui::kCyan : visible_color;

    SetColors(m_locked_dot, locked_color, locked_color);
    SetColors(m_unverified_dot,visible_color, visible_color);
    // Always red, since it's an error, so it needs an outline on red
    SetColors(
        m_bluetooth_dot, ui::kRed, lv_color_eq(background, ui::kRed) ? ui::kBlack : ui::kRed);

    lv_obj_set_hidden(m_bluetooth_dot, m_state.Get<AS::bluetooth::connected>());
    lv_obj_set_hidden(m_locked_dot, !m_state.Get<AS::screen_locked>());
    lv_obj_set_hidden(m_unverified_dot, !m_state.Get<AS::ota::application_updated>());
}
