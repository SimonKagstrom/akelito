#pragma once

#include "screen_base.hh"

/**
 * Shown in standby mode, i.e., while the watch sleeps on the bench. Left when it's picked up,
 * which ends standby mode
 */
class NightScreen final : public ScreenBase
{
public:
    NightScreen(lv_display_t* display, IScreenNavigator& navigator);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;
};
