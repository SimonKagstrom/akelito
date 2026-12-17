#pragma once

#include "i_screen.hh"
#include "i_screen_navigator.hh"

#include <etl/vector.h>

class ScreenStack final : public IScreenNavigator
{
public:
    static constexpr auto kMaxDepth = 8;

    /** The first pushed screen is the home screen, which can't be popped */
    void Push(IScreen& screen) final;
    void Pop() final;

    /**
     * @brief Make @a screen the home screen. It's activated if it's shown, i.e., if the home
     * screen is the only one, and otherwise when the screens above it are popped
     *
     * @a screen must not be on the stack already, unless it's the home screen
     */
    void ReplaceHome(IScreen& screen);

    /** The visible screen. At least one screen must have been pushed */
    IScreen& Top();

    size_t Depth() const
    {
        return m_stack.size();
    }

private:
    etl::vector<IScreen*, kMaxDepth> m_stack;
};
