#include "indicators.hh"

#include "message_font.h"
#include "ui_style.hh"

Indicators::Indicators(ApplicationState& state)
    : m_state(state)
{
    m_locked_label = ui::CreateLabel(lv_layer_top(), &message_font, "•");
    lv_obj_align(m_locked_label, LV_ALIGN_BOTTOM_RIGHT, 0, 6);
    lv_obj_set_style_text_color(m_locked_label, lv_color_make(0, 0, 255), LV_PART_MAIN);
    lv_obj_set_hidden(m_locked_label, true);

    m_bluetooth_label = ui::CreateLabel(lv_layer_top(), &message_font, "•");
    lv_obj_align_to(m_bluetooth_label, m_locked_label, LV_ALIGN_OUT_LEFT_TOP, 0, 0);
    lv_obj_set_style_text_color(m_bluetooth_label, lv_color_make(255, 0, 0), LV_PART_MAIN);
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
    lv_obj_set_hidden(m_bluetooth_label, m_state.Get<AS::bluetooth_connected>());
    lv_obj_set_hidden(m_locked_label, !m_state.Get<AS::screen_locked>());
}
