#pragma once

#include "application_state.hh"
#include "drag_scroller.hh"
#include "header_dragger.hh"
#include "messages.hh"
#include "screen_base.hh"
#include "swipe_detector.hh"
#include "timer_manager.hh"

#include <functional>
#include <optional>
#include <span>

/**
 * Shows the newest message: a bar with a small clock and the title, colored by the source, then
 * the body. Dragging the bar out to the left dismisses the message, and dragging the body up/down
 * scrolls it under the bar.
 *
 * Tapping the bar, or swiping sideways on the body, nudges the bar to show that it can be dragged.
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
    void OnDeactivation() final;

    void HandleBarDrag(const HeaderDragger::Drag& drag);
    // Stop dragging and animations, and put the bar back
    void ResetBar();
    // From where it is
    void SlideBarBack();
    // Dismisses the message when it's out
    void SlideBarOut();
    void NudgeBar();

    os::TimerManager& m_timer_manager;
    ApplicationState& m_state;
    std::function<void(uint32_t id)> m_on_dismiss;
    std::span<const MSG::message> m_messages;
    // The message to dismiss, while its bar slides out
    std::optional<uint32_t> m_dismissed_id;
    HeaderDragger m_header_dragger;
    SwipeDetector m_swipe_detector;
    DragScroller m_drag_scroller;

    os::TimerHandle m_scroll_timer;
    os::TimerHandle m_dismiss_timer;

    // Black, and revealed when the bar is dragged
    lv_obj_t* m_header {nullptr};
    lv_obj_t* m_bar {nullptr};
    // The time, or the call icon during calls
    lv_obj_t* m_clock_label {nullptr};
    lv_obj_t* m_count_label {nullptr};
    lv_obj_t* m_title_label {nullptr};
    lv_obj_t* m_body {nullptr};
    lv_obj_t* m_body_label {nullptr};
};
