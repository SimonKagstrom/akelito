#pragma once

#include "application_state.hh"
#include "screen_base.hh"
#include "touch_tracker.hh"

#include <array>
#include <functional>
#include <optional>

/** Icon buttons for various things, below the time of day. The settings don't do anything yet */
class MenuScreen final : public ScreenBase
{
public:
    /**
     * @param on_info called when the info button is pressed
     * @param on_settings called when the settings button is pressed
     * @param on_find_phone called when the find phone button is pressed
     * @param on_update called when the firmware update button is pressed
     */
    MenuScreen(lv_display_t* display,
               IScreenNavigator& navigator,
               ApplicationState& state,
               std::function<void()> on_info,
               std::function<void()> on_settings,
               std::function<void()> on_find_phone,
               std::function<void()> on_update);

private:
    struct Button
    {
        lv_obj_t* container {nullptr};
        lv_obj_t* icon {nullptr};
        std::function<void()> on_press;
    };

    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;
    void OnDeactivation() final;

    static Button CreateButton(lv_obj_t* parent, const char* icon, std::function<void()> on_press);

    ApplicationState& m_state;
    // What's shown
    std::optional<bool> m_locked;
    TouchTracker m_touch_tracker;

    // The time, or the call icon during calls
    lv_obj_t* m_clock_label {nullptr};
    // Info, settings, find phone and firmware update
    std::array<Button, 4> m_buttons;
};
