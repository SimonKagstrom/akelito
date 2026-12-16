#include "incoming_call_screen.hh"

#include "icons_font.h"
#include "icons_font_symbols.hh"
#include "message_font.h"
#include "ui_colors.hh"
#include "ui_style.hh"

namespace
{

constexpr auto kSidePadding = 4;
constexpr auto kIconGap = 12;

} // namespace

IncomingCallScreen::IncomingCallScreen(lv_display_t* display, IScreenNavigator& navigator)
    : ScreenBase(display, navigator)
{
    ui::StyleScreen(m_screen);
    lv_obj_set_style_text_font(m_screen, &message_font, LV_PART_MAIN);

    // Everything centered, like on phones
    lv_obj_set_flex_flow(m_screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        m_screen, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(m_screen, kSidePadding, LV_PART_MAIN);
    lv_obj_set_style_pad_row(m_screen, 0, LV_PART_MAIN);

    m_phone_icon_label =
        ui::CreateLabel(m_screen, &icons_font, icons_font_symbols::kCall);
    lv_obj_set_style_text_color(m_phone_icon_label, ui::kGreen, LV_PART_MAIN);
    lv_obj_set_style_margin_bottom(m_phone_icon_label, kIconGap, LV_PART_MAIN);

    for (auto label : {&m_name_label, &m_number_label})
    {
        *label = ui::CreateLabel(m_screen);
        // One line, ending with "..." if too long. The height must be fixed for that
        lv_obj_set_size(*label, lv_pct(100), lv_font_get_line_height(&message_font));
        lv_obj_set_style_text_align(*label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_label_set_long_mode(*label, LV_LABEL_LONG_MODE_DOTS);
    }
}

void
IncomingCallScreen::SetCaller(const MSG::incoming_call& call)
{
    // Unknown callers have no name, so show only the number then
    const auto has_name = !call.caller_name.empty();

    lv_label_set_text(m_name_label,
                      has_name ? call.caller_name.c_str() : call.caller_number.c_str());
    lv_label_set_text(m_number_label, call.caller_number.c_str());
    lv_obj_set_hidden(m_number_label, !has_name);
}

std::optional<milliseconds>
IncomingCallScreen::Update()
{
    return std::nullopt;
}

void
IncomingCallScreen::HandleInput(const hal::IInput::Event&)
{
    // Answered or declined on the phone, for now
}
