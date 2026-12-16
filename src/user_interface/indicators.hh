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

    /** Show/hide the indicators from the current state */
    void Update();

private:
    ApplicationState& m_state;

    // Shown while bluetooth is disconnected
    lv_obj_t* m_bluetooth_label {nullptr};
    lv_obj_t* m_locked_label {nullptr};
};
