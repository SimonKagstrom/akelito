#include "header_dragger.hh"

#include <algorithm>

std::optional<HeaderDragger::Drag>
HeaderDragger::OnInput(const hal::IInput::Event& event, int header_height)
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
        m_dragging = touch->start_y < header_height;
    }
    if (!m_dragging)
    {
        return std::nullopt;
    }

    m_offset = std::clamp<int>(-touch->dx, 0, hal::GetDisplayExtents().width);
    if (touch->phase == TouchTracker::Phase::kUp)
    {
        return Release();
    }

    return Drag {.offset = m_offset, .state = State::kDragging};
}

void
HeaderDragger::Cancel()
{
    m_tracker.Cancel();
    m_dragging = false;
}

HeaderDragger::Drag
HeaderDragger::Release()
{
    m_dragging = false;

    return {.offset = m_offset,
            .state = m_offset < kDismissOffset ? State::kReleasedBack : State::kReleasedOut};
}
