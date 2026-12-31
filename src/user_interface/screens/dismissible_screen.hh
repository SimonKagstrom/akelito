#pragma once

#include "application_state.hh"
#include "drag_scroller.hh"
#include "header_dragger.hh"
#include "screen_base.hh"
#include "source_color.hh"
#include "swipe_detector.hh"
#include "timer_manager.hh"

/**
 * A colored bar with a small clock and a title, and a text below it. Dragging the bar out to the
 * left dismisses the screen, and dragging the text up/down scrolls it under the bar.
 *
 * Tapping the bar, or swiping sideways on the text, nudges the bar to show that it can be dragged.
 */
class DismissibleScreen : public ScreenBase
{
protected:
    DismissibleScreen(lv_display_t* display,
                      IScreenNavigator& navigator,
                      os::TimerManager& timer_manager,
                      ApplicationState& state);

    /**
     * The bar has been dragged out, and stays there until ResetBar(). Not called if the bar is
     * reset, or the screen deactivated, while it slides out
     */
    virtual void OnDismissed() = 0;

    // Call these if overridden
    std::optional<milliseconds> Update() override;
    void HandleInput(const hal::IInput::Event& event) override;
    void OnDeactivation() override;

    /// The color of the bar. Labels added to the bar should be there already
    void SetColor(SourceColor color);
    /// Scrolls once if it's too long
    void SetTitle(const char* title);
    void SetBody(const char* body);

    /// Show or hide everything here, for other contents on a black background. Resets the bar
    void ShowContents(bool show);

    /// Stop dragging and animations, and put the bar back
    void ResetBar();

    ApplicationState& m_state;
    os::TimerManager& m_timer_manager;
    lv_obj_t* m_bar {nullptr};
    /// The scrolled part, under the bar. For other contents than the text
    lv_obj_t* m_body {nullptr};

private:
    void HandleBarDrag(const HeaderDragger::Drag& drag);
    // From where it is
    void SlideBarBack();
    // Dismisses the screen when it's out
    void SlideBarOut();
    void NudgeBar();

    HeaderDragger m_header_dragger;
    SwipeDetector m_swipe_detector;
    DragScroller m_drag_scroller;

    os::TimerHandle m_scroll_timer;
    os::TimerHandle m_dismiss_timer;

    // Black, and revealed when the bar is dragged
    lv_obj_t* m_header {nullptr};
    // The time, or the call icon during calls
    lv_obj_t* m_clock_label {nullptr};
    lv_obj_t* m_title_label {nullptr};
    lv_obj_t* m_body_label {nullptr};

    // While the bar slides out, and until it's reset
    bool m_dismissing {false};
};
