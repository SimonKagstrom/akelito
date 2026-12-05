#pragma once

class IScreen;

class IScreenNavigator
{
public:
    virtual ~IScreenNavigator() = default;

    /** Show @a screen on top. If it's already on the stack, return to it instead */
    virtual void Push(IScreen& screen) = 0;

    /** Return to the previous screen. Does nothing on the home (bottom) screen */
    virtual void Pop() = 0;
};
