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

    /** The visible screen. At least one screen must have been pushed */
    IScreen& Top();

    size_t Depth() const
    {
        return m_stack.size();
    }

private:
    etl::vector<IScreen*, kMaxDepth> m_stack;
};
