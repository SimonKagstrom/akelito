#pragma once

#include "i_screen.hh"
#include "i_screen_navigator.hh"
#include "ui_display.hh"

#include <lvgl.h>

// An LVGL screen, which stays on the display it's created on. Create it from the UI thread
class ScreenBase : public IScreen
{
public:
    ScreenBase(lv_display_t* display, IScreenNavigator& navigator)
        : m_navigator(navigator)
        , m_screen(ui::CreateScreen(display))
    {
    }

    ~ScreenBase() override
    {
        lv_obj_delete(m_screen);
    }

    ScreenBase(const ScreenBase&) = delete;
    ScreenBase& operator=(const ScreenBase&) = delete;

    void Activate() final
    {
        OnActivation();
        lv_screen_load(m_screen);
    }

    void Deactivate() final
    {
        OnDeactivation();
    }

protected:
    virtual void OnActivation()
    {
    }

    virtual void OnDeactivation()
    {
    }

    IScreenNavigator& m_navigator;
    lv_obj_t* m_screen;
};
