#include "clock_screen.hh"
#include <lvgl.h>

ClockScreen::ClockScreen(IScreenNavigator& navigator)
    : ScreenBase(navigator)
{
}

std::optional<milliseconds>
ClockScreen::Update()
{
    return std::nullopt;
}

void
ClockScreen::HandleInput(const hal::IInput::Event& event [[maybe_unused]])
{
}
