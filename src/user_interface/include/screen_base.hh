#pragma once

#include "i_screen.hh"
#include "i_screen_navigator.hh"

#include <lvgl.h>

// An LVGL screen. Requires an LVGL display, i.e., create it from the UI thread after startup
class ScreenBase : public IScreen
{
public:
    explicit ScreenBase(IScreenNavigator& navigator)
        : m_navigator(navigator)
        , m_screen(lv_obj_create(nullptr))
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
