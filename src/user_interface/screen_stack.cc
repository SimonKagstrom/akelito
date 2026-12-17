#include "screen_stack.hh"

#include "debug_assert.hh"

#include <algorithm>

void
ScreenStack::Push(IScreen& screen)
{
    if (!m_stack.empty() && m_stack.back() == &screen)
    {
        return;
    }

    if (!m_stack.empty())
    {
        m_stack.back()->Deactivate();
    }

    if (auto it = std::ranges::find(m_stack, &screen); it != m_stack.end())
    {
        // Already on the stack. Unwind to it, without activating the screens in between
        m_stack.erase(it + 1, m_stack.end());
    }
    else
    {
        debug_assert(!m_stack.full());
        m_stack.push_back(&screen);
    }

    screen.Activate();
}

void
ScreenStack::Pop()
{
    if (m_stack.size() <= 1)
    {
        return;
    }

    m_stack.back()->Deactivate();
    m_stack.pop_back();
    m_stack.back()->Activate();
}

void
ScreenStack::ReplaceHome(IScreen& screen)
{
    debug_assert(!m_stack.empty());

    if (m_stack.front() == &screen)
    {
        return;
    }
    debug_assert(std::ranges::find(m_stack, &screen) == m_stack.end());

    const auto shown = m_stack.size() == 1;
    if (shown)
    {
        m_stack.front()->Deactivate();
    }
    m_stack.front() = &screen;
    if (shown)
    {
        screen.Activate();
    }
}

IScreen&
ScreenStack::Top()
{
    debug_assert(!m_stack.empty());

    return *m_stack.back();
}
