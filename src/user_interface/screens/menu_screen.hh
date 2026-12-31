#pragma once

#include "button_grid_screen.hh"

#include <functional>

/** Buttons for various things */
class MenuScreen final : public ButtonGridScreen
{
public:
    /**
     * @param on_info called when the info button is pressed
     * @param on_settings called when the settings button is pressed
     * @param on_find_phone called when the find phone button is pressed
     * @param on_update called when the firmware update button is pressed
     */
    MenuScreen(lv_display_t* display,
               IScreenNavigator& navigator,
               ApplicationState& state,
               std::function<void()> on_info,
               std::function<void()> on_settings,
               std::function<void()> on_find_phone,
               std::function<void()> on_update);
};
