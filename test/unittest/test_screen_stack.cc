#include "screen_stack.hh"
#include "test.hh"

#include <string>
#include <vector>

namespace
{

// Records activations and deactivations, in order
class FakeScreen final : public IScreen
{
public:
    FakeScreen(std::string name, std::vector<std::string>& log)
        : m_name(std::move(name))
        , m_log(log)
    {
    }

    void Activate() final
    {
        m_log.push_back("+" + m_name);
    }

    void Deactivate() final
    {
        m_log.push_back("-" + m_name);
    }

    std::optional<milliseconds> Update() final
    {
        return std::nullopt;
    }

    void HandleInput(const hal::IInput::Event&) final
    {
    }

private:
    const std::string m_name;
    std::vector<std::string>& m_log;
};

class Fixture
{
public:
    Fixture()
    {
        stack.Push(home);
        log.clear();
    }

    std::vector<std::string> log;
    FakeScreen home {"home", log};
    FakeScreen other_home {"other_home", log};
    FakeScreen message {"message", log};
    ScreenStack stack;
};

} // namespace

TEST_SUITE_BEGIN("screen_stack");

TEST_CASE_FIXTURE(Fixture, "the home screen can be replaced")
{
    WHEN("it's shown")
    {
        stack.ReplaceHome(other_home);

        THEN("the new one is shown instead")
        {
            CHECK(&stack.Top() == &other_home);
            CHECK(stack.Depth() == 1);
            CHECK(log == std::vector<std::string> {"-home", "+other_home"});
        }
        AND_THEN("it can't be popped")
        {
            stack.Pop();
            CHECK(&stack.Top() == &other_home);
        }
    }

    WHEN("it's covered by another screen")
    {
        stack.Push(message);
        log.clear();

        stack.ReplaceHome(other_home);

        THEN("the covering screen stays, and the new home screen is shown when it's popped")
        {
            CHECK(&stack.Top() == &message);
            CHECK(log.empty());

            stack.Pop();
            CHECK(&stack.Top() == &other_home);
            CHECK(log == std::vector<std::string> {"-message", "+other_home"});
        }
    }

    WHEN("it's replaced by itself")
    {
        stack.ReplaceHome(home);

        THEN("nothing happens")
        {
            CHECK(&stack.Top() == &home);
            CHECK(log.empty());
        }
    }
}

TEST_SUITE_END();
