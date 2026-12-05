#pragma once

#include "screen_base.hh"

// The watch face, and the home screen
class ClockScreen final : public ScreenBase
{
public:
    explicit ClockScreen(IScreenNavigator& navigator);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;
};
