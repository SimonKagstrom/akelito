#pragma once

#include "dismissible_screen.hh"
#include "touch_tracker.hh"

#include <functional>
#include <vector>

/**
 * The settings, i.e., AS::configuration. Tapping one, also on its text, toggles it.
 *
 * Closed when the bar is dragged out, or after a while without input.
 */
class SettingsScreen final : public DismissibleScreen
{
public:
    static constexpr auto kInactivityTimeout = 10s;

    SettingsScreen(lv_display_t* display,
                   IScreenNavigator& navigator,
                   os::TimerManager& timer_manager,
                   ApplicationState& state);

private:
    struct Toggle
    {
        // The text and the switch
        lv_obj_t* container {nullptr};
        lv_obj_t* toggle_switch {nullptr};
        std::function<bool()> is_on;
        std::function<void()> on_toggle;
    };

    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;
    void OnActivation() final;
    void OnDeactivation() final;
    void OnDismissed() final;

    /// A toggle for a bool in the application state
    template <typename Parameter>
    Toggle CreateToggle(lv_obj_t* parent, const char* text)
    {
        return CreateToggle(
            parent,
            text,
            [this]() { return m_state.Get<Parameter>(); },
            [this]() { m_state.Set<Parameter>(!m_state.Get<Parameter>()); });
    }

    static Toggle CreateToggle(lv_obj_t* parent,
                               const char* text,
                               std::function<bool()> is_on,
                               std::function<void()> on_toggle);

    void RestartInactivityTimer();

    TouchTracker m_touch_tracker;
    // Only while shown
    os::TimerHandle m_inactivity_timer;

    std::vector<Toggle> m_toggles;
};
