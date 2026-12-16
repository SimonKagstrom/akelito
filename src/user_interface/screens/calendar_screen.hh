#pragma once

#include "screen_base.hh"

/** The upcoming calendar events. Only a placeholder for now */
class CalendarScreen final : public ScreenBase
{
public:
    CalendarScreen(lv_display_t* display, IScreenNavigator& navigator);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;
};
