#pragma once

#include "dismissible_screen.hh"
#include "messages.hh"

#include <functional>
#include <span>

/**
 * Shows the newest message: the title in the bar, colored by the source, then the body. Dragging
 * the bar out dismisses the message.
 */
class MessageScreen final : public DismissibleScreen
{
public:
    MessageScreen(lv_display_t* display,
                  IScreenNavigator& navigator,
                  os::TimerManager& timer_manager,
                  ApplicationState& state,
                  std::function<void(uint32_t id)> on_dismiss);

    /** The messages, oldest first. Must stay valid until the next call */
    void SetMessages(std::span<const MSG::message> messages);

private:
    void HandleInput(const hal::IInput::Event& event) final;
    void OnDismissed() final;

    std::function<void(uint32_t id)> m_on_dismiss;
    std::span<const MSG::message> m_messages;

    lv_obj_t* m_count_label {nullptr};
};
