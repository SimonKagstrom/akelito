#include "screen_dragger.hh"

#include <algorithm>

std::optional<ScreenDragger::Drag>
ScreenDragger::OnInput(const hal::IInput::Event& event)
{
    const auto touch = m_tracker.OnInput(event);
    if (!touch)
    {
        return std::nullopt;
    }

    if (touch->phase == TouchTracker::Phase::kDown)
    {
        if (m_dragging)
        {
            // The touch up was lost, so release it where it was
            m_tracker.Cancel();
            return Release();
        }
        m_dragging = touch->start_y < kGrabHeight;
    }
    if (!m_dragging)
    {
        return std::nullopt;
    }

    m_offset = std::clamp<int>(touch->dy, 0, hal::GetDisplayExtents().height);
    if (touch->phase == TouchTracker::Phase::kUp)
    {
        return Release();
    }

    return Drag {.offset = m_offset, .state = State::kDragging};
}

void
ScreenDragger::Cancel()
{
    m_tracker.Cancel();
    m_dragging = false;
}

ScreenDragger::Drag
ScreenDragger::Release()
{
    m_dragging = false;

    return {.offset = m_offset,
            .state = m_offset < kSwitchOffset ? State::kReleasedToTop : State::kReleasedToBottom};
}
