#pragma once

#include "application_state.hh"
#include "messages.hh"
#include "screen_base.hh"
#include "swipe_detector.hh"
#include "timer_manager.hh"

#include <functional>
#include <span>

/**
 * Shows the newest message: a pane with a small clock and the title, colored by the source, then
 * the body. Swiping left or pressing the button dismisses it, and swiping up/down scrolls the body
 * a page.
 */
class MessageScreen final : public ScreenBase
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
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    // 1 shows the next page, -1 the previous
    void ScrollPage(int direction);

    os::TimerManager& m_timer_manager;
    ApplicationState& m_state;
    std::function<void(uint32_t id)> m_on_dismiss;
    std::span<const MSG::message> m_messages;
    SwipeDetector m_swipe_detector;

    os::TimerHandle m_scroll_timer;

    lv_obj_t* m_header {nullptr};
    // The time, or the call icon during calls
    lv_obj_t* m_clock_label {nullptr};
    lv_obj_t* m_count_label {nullptr};
    lv_obj_t* m_title_label {nullptr};
    lv_obj_t* m_body {nullptr};
    lv_obj_t* m_body_label {nullptr};
};
