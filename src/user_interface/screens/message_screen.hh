#pragma once

#include "messages.hh"
#include "screen_base.hh"
#include "swipe_detector.hh"

#include <functional>
#include <span>

/**
 * Shows the newest message: the origin and title on colored rows coming in from the sides, then
 * the body. Swiping left
 * dismisses it, swiping up/down scrolls the body a page, and the button returns to the previous
 * screen.
 */
class MessageScreen final : public ScreenBase
{
public:
    MessageScreen(IScreenNavigator& navigator, std::function<void(uint32_t id)> on_dismiss);

    /** The messages, oldest first. Must stay valid until the next call */
    void SetMessages(std::span<const MSG::message> messages);

private:
    std::optional<milliseconds> Update() final;
    void HandleInput(const hal::IInput::Event& event) final;

    // The side which continues outside the screen
    enum class OpenSide : uint8_t
    {
        kLeft,
        kRight,
    };

    // A row with a background color and a white border, rounded on the closed side
    lv_obj_t* CreateRow(lv_color_t background, OpenSide open_side);

    // 1 shows the next page, -1 the previous
    void ScrollPage(int direction);

    std::function<void(uint32_t id)> m_on_dismiss;
    std::span<const MSG::message> m_messages;
    SwipeDetector m_swipe_detector;

    lv_obj_t* m_source_label {nullptr};
    lv_obj_t* m_count_label {nullptr};
    lv_obj_t* m_title_label {nullptr};
    lv_obj_t* m_body {nullptr};
    lv_obj_t* m_body_label {nullptr};
};
