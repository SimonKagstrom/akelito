#pragma once

#include "hal/i_display_brightness.hh"
#include "hal/i_power_control.hh"

/**
 * A backlight which keeps another object resumed while lit, and suspended while off.
 *
 * E.g., the memory LCD's VCOM inversion (EXTCOMIN) is only visible with the backlight, so it can
 * run at a low rate otherwise.
 */
class BacklightPowerLink : public hal::IDisplayBrightness
{
public:
    /**
     * @brief Suspend the object, since the backlight is off at start
     *
     * @param backlight the backlight to control
     * @param object resumed before the backlight is lit, and suspended after it's turned off
     */
    BacklightPowerLink(hal::IDisplayBrightness& backlight, hal::IPowerControl& object);

    void SetBrightness(uint8_t percent) final;

private:
    hal::IDisplayBrightness& m_backlight;
    hal::IPowerControl& m_object;
    bool m_lit {false};
};
