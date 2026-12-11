#pragma once

#include "application_state.hh"

#include <lvgl.h>

/** Status indicators, on the LVGL top layer, i.e., drawn on top of all screens */
class Indicators final
{
public:
    /** Requires an LVGL display, i.e., create it from the UI thread after startup */
    explicit Indicators(ApplicationState& state);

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
