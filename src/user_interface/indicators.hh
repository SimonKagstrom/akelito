#pragma once

#include "application_state.hh"

#include <lvgl.h>

/** Status indicators, on the top layer of a display, i.e., drawn on top of all its screens */
class Indicators final
{
public:
    /** Create it from the UI thread */
    Indicators(lv_display_t* display, ApplicationState& state);

    ~Indicators();

    Indicators(const Indicators&) = delete;
    Indicators& operator=(const Indicators&) = delete;

    /**
     * Show/hide the indicators from the current state, in colors visible on the background of the
     * active screen. Call it after the screen has been updated.
     */
    void Update();

private:
    ApplicationState& m_state;
    lv_display_t* m_display;

    // Red, shown while bluetooth is disconnected. Top right
    lv_obj_t* m_bluetooth_dot {nullptr};
    // White or black, shown while the screen is locked. Top left
    lv_obj_t* m_locked_dot {nullptr};
    // White or black, shown until a new application is known to work, i.e., while the watchdog will
    // reset it. Top middle
    lv_obj_t* m_unverified_dot {nullptr};
};
