#include "indicators.hh"

#include "message_font.h"
#include "ui_colors.hh"
#include "ui_style.hh"

Indicators::Indicators(lv_display_t* display, ApplicationState& state)
    : m_state(state)
{
    auto top_layer = lv_display_get_layer_top(display);

    m_locked_label = ui::CreateLabel(top_layer, &message_font, "•");
    lv_obj_align(m_locked_label, LV_ALIGN_BOTTOM_RIGHT, 0, 6);
    lv_obj_set_style_text_color(m_locked_label, ui::kWhite, LV_PART_MAIN);
    lv_obj_set_hidden(m_locked_label, true);

    m_bluetooth_label = ui::CreateLabel(top_layer, &message_font, "•");
    lv_obj_align_to(m_bluetooth_label, m_locked_label, LV_ALIGN_OUT_LEFT_TOP, 0, 0);
    lv_obj_set_style_text_color(m_bluetooth_label, ui::kRed, LV_PART_MAIN);
    lv_obj_set_hidden(m_bluetooth_label, true);
}

Indicators::~Indicators()
{
    lv_obj_delete(m_bluetooth_label);
    lv_obj_delete(m_locked_label);
}

void
Indicators::Update()
{
    lv_obj_set_hidden(m_bluetooth_label, m_state.Get<AS::bluetooth::connected>());
    lv_obj_set_hidden(m_locked_label, !m_state.Get<AS::screen_locked>());
}
