#include "backlight_power_link.hh"

BacklightPowerLink::BacklightPowerLink(hal::IDisplayBrightness& backlight,
                                       hal::IPowerControl& object)
    : m_backlight(backlight)
    , m_object(object)
{
    m_object.Suspend();
}

void
BacklightPowerLink::SetBrightness(uint8_t percent)
{
    const auto lit = percent > 0;

    if (lit && !m_lit)
    {
        m_object.Resume();
    }

    m_backlight.SetBrightness(percent);

    if (!lit && m_lit)
    {
        m_object.Suspend();
    }
    m_lit = lit;
}
