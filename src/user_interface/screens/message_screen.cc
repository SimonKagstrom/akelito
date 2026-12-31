#include "message_screen.hh"

#include "ui_style.hh"

#include <fmt/format.h>

MessageScreen::MessageScreen(lv_display_t* display,
                             IScreenNavigator& navigator,
                             os::TimerManager& timer_manager,
                             ApplicationState& state,
                             std::function<void(uint32_t id)> on_dismiss)
    : DismissibleScreen(display, navigator, timer_manager, state)
    , m_on_dismiss(std::move(on_dismiss))
{
    // The number of other messages, in the corner beside the clock
    m_count_label = ui::CreateLabel(m_bar);
    lv_obj_set_floating(m_count_label, true);
    lv_obj_align(m_count_label, LV_ALIGN_TOP_RIGHT, 0, 0);
}

void
MessageScreen::SetMessages(std::span<const MSG::message> messages)
{
    m_messages = messages;
    // A drag of the previous message must not dismiss this one
    ResetBar();
    if (m_messages.empty())
    {
        return;
    }

    const auto& newest = m_messages.back();

    SetColor(SourceToColor(newest.source));
    SetTitle(newest.title.c_str());
    SetBody(newest.body.c_str());
    if (m_messages.size() > 1)
    {
        lv_label_set_text(m_count_label, fmt::format("+{}", m_messages.size() - 1).c_str());
    }
    else
    {
        lv_label_set_text(m_count_label, "");
    }
}

void
MessageScreen::HandleInput(const hal::IInput::Event& event)
{
    // Nothing to do until the next message is shown
    if (m_messages.empty())
    {
        return;
    }

    DismissibleScreen::HandleInput(event);
}

void
MessageScreen::OnDismissed()
{
    // Still the dragged one, since new messages reset the bar. Updates the messages (which resets
    // the bar), and pops the screen if there are no more
    m_on_dismiss(m_messages.back().id);
}
