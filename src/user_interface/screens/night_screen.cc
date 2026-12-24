#include "night_screen.hh"

#include "icons_font_big.h"
#include "icons_font_big_symbols.hh"
#include "message_font.h"
#include "ui_colors.hh"
#include "ui_style.hh"

namespace
{

constexpr auto kIconGap = 12;

} // namespace

NightScreen::NightScreen(lv_display_t* display, IScreenNavigator& navigator)
    : ScreenBase(display, navigator)
{
    ui::StyleScreen(m_screen);

    // Centered, like the incoming call screen
    lv_obj_set_flex_flow(m_screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        m_screen, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(m_screen, 0, LV_PART_MAIN);

    auto moon = ui::CreateLabel(m_screen, &icons_font_big, icons_font_big_symbols::kBedtime);
    lv_obj_set_style_text_color(moon, ui::kWhite, LV_PART_MAIN);
    lv_obj_set_style_margin_bottom(moon, kIconGap, LV_PART_MAIN);

    ui::CreateLabel(m_screen, &message_font, "Zzz...");
}

std::optional<milliseconds>
NightScreen::Update()
{
    return std::nullopt;
}

void
NightScreen::HandleInput(const hal::IInput::Event&)
{
    // Left on motion, which picking it up to touch it gives
}
