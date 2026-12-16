#include "calendar_screen.hh"

#include "message_font.h"
#include "ui_colors.hh"
#include "ui_style.hh"

namespace
{

constexpr auto kPadding = 4;

} // namespace

CalendarScreen::CalendarScreen(lv_display_t* display, IScreenNavigator& navigator)
    : ScreenBase(display, navigator)
{
    ui::StyleScreen(m_screen);
    // Unlike the clock, to tell them apart when dragged
    lv_obj_set_style_bg_color(m_screen, ui::kWhite, LV_PART_MAIN);

    auto title = ui::CreateLabel(m_screen, &message_font, "Calendar");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, kPadding);

    auto text = ui::CreateLabel(m_screen, &message_font, "The upcoming events will be here");
    lv_obj_set_width(text, lv_pct(100));
    lv_obj_set_style_pad_hor(text, kPadding, LV_PART_MAIN);
    lv_obj_align(text, LV_ALIGN_TOP_LEFT, 0, 2 * lv_font_get_line_height(&message_font));

    for (auto label : {title, text})
    {
        lv_obj_set_style_text_color(label, ui::kBlack, LV_PART_MAIN);
    }
}

std::optional<milliseconds>
CalendarScreen::Update()
{
    return std::nullopt;
}

void
CalendarScreen::HandleInput(const hal::IInput::Event&)
{
}
