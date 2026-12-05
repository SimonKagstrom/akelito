#pragma once

#include "hal/i_input.hh"
#include "time.hh"

#include <optional>

class IScreen
{
public:
    virtual ~IScreen() = default;

    /** Show the screen. Called when it becomes the top of the screen stack */
    virtual void Activate() = 0;

    /** Called when another screen is pushed on top of it, or when it's popped */
    virtual void Deactivate() = 0;

    /**
     * Update what has changed. Called on the top screen on each UI thread activation.
     *
     * @return the time until the next wanted update, or nullopt to wait for an event
     */
    virtual std::optional<milliseconds> Update() = 0;

    /** Handle an input event. Only the top screen gets these */
    virtual void HandleInput(const hal::IInput::Event& event) = 0;
};
