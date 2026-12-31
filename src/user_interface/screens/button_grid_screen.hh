#pragma once

#include "application_state.hh"
#include "screen_base.hh"
#include "touch_tracker.hh"

#include <array>
#include <functional>
#include <optional>

/// Four icon buttons (two rows of two), below the time of day
class ButtonGridScreen : public ScreenBase
{
protected:
    struct ButtonConfiguration
    {
        /// From icons_font_symbols
        const char* icon;
        lv_color_t color;
        std::function<void()> on_press;
    };

    /// Row by row
    using ButtonConfigurations = std::array<ButtonConfiguration, 4>;

    /// @param background black or white. The locked buttons have the other one
    ButtonGridScreen(lv_display_t* display,
                     IScreenNavigator& navigator,
                     ApplicationState& state,
                     lv_color_t background,
                     ButtonConfigurations buttons);

    // Call these if overridden
    std::optional<milliseconds> Update() override;
    void HandleInput(const hal::IInput::Event& event) override;
    void OnDeactivation() override;

    ApplicationState& m_state;

private:
    struct Button
    {
        lv_obj_t* container {nullptr};
        lv_obj_t* icon {nullptr};
        lv_color_t color;
        std::function<void()> on_press;
    };

    static Button CreateButton(lv_obj_t* parent, ButtonConfiguration configuration);
    void SetButtonColors(bool locked);

    const lv_color_t m_background;
    // Of the clock and the locked buttons
    const lv_color_t m_foreground;
    // What's shown
    std::optional<bool> m_locked;
    TouchTracker m_touch_tracker;

    // The time, or the call icon during calls
    lv_obj_t* m_clock_label {nullptr};
    std::array<Button, std::tuple_size_v<ButtonConfigurations>> m_buttons;
};
