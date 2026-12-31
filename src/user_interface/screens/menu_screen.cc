#include "menu_screen.hh"

#include "icons_font_symbols.hh"
#include "ui_colors.hh"

#include <utility>

using namespace icons_font_symbols;

// Every second home screen is white, to tell them apart when dragged
MenuScreen::MenuScreen(lv_display_t* display,
                       IScreenNavigator& navigator,
                       ApplicationState& state,
                       std::function<void()> on_info,
                       std::function<void()> on_settings,
                       std::function<void()> on_find_phone,
                       std::function<void()> on_update)
    : ButtonGridScreen(display,
                       navigator,
                       state,
                       ui::kWhite,
                       {{
                           {kInfo, ui::kGreen, std::move(on_info)},
                           {kSettings, ui::kGreen, std::move(on_settings)},
                           {kMobileSound, ui::kGreen, std::move(on_find_phone)},
                           {kSystemUpdateAlt, ui::kGreen, std::move(on_update)},
                       }})
{
}
