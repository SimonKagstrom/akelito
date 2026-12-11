#include "hal/mock/mock_gpio.hh"
#include "hal/mock/mock_touch.hh"
#include "input.hh"
#include "test.hh"
#include "thread_fixture.hh"

#include <vector>

namespace
{

class Fixture : public ThreadFixture
{
public:
    using EventType = hal::IInput::EventType;

    void CreateInput(bool touch_has_irq = true)
    {
        m_button_irq = NAMED_ALLOW_CALL(button, AttachIrqListener(_))
                           .LR_SIDE_EFFECT(on_button = _1)
                           .RETURN(ListenerCookie([]() { /* NOP */ }));
        m_touch_irq = NAMED_ALLOW_CALL(touch, AttachIrqListener(_))
                          .LR_SIDE_EFFECT(on_touch = _1)
                          .RETURN(touch_has_irq ? ListenerCookie([]() { /* NOP */ })
                                                : ListenerCookie());
        m_touch_data = NAMED_ALLOW_CALL(touch, GetActiveTouchData())
                           .LR_RETURN(std::span<const hal::ITouch::Data>(touch_data));

        input = std::make_unique<Input>(button, touch, state);
        m_listener = input->AttachListener([this](auto event) { events.push_back(event); });
        SetThread(input.get());
    }

    // Starts locked, so the touch screen is suspended right away
    void Start()
    {
        REQUIRE_CALL(touch, Suspend());
        input->Start("input");
        RunLoopWhileReady();
    }

    void PressButton()
    {
        on_button(true);
        on_button(false);
        RunLoopWhileReady();
    }

    void Feed(std::vector<hal::ITouch::Data> data)
    {
        touch_data = std::move(data);
        on_touch();
        RunLoopWhileReady();
        touch_data.clear();
    }

    void Touch()
    {
        Feed({{.pressed = true, .was_pressed = false, .x = 10, .y = 20}});
    }

    MockGpio button;
    MockPowerTouch touch;
    ApplicationState state;

    std::function<void(bool)> on_button;
    std::function<void()> on_touch;
    std::vector<hal::ITouch::Data> touch_data;
    std::vector<hal::IInput::Event> events;

    std::unique_ptr<Input> input;

private:
    std::unique_ptr<trompeloeil::expectation> m_button_irq;
    std::unique_ptr<trompeloeil::expectation> m_touch_irq;
    std::unique_ptr<trompeloeil::expectation> m_touch_data;
    ListenerCookie m_listener;
};

} // namespace

TEST_SUITE_BEGIN("input");

TEST_CASE_FIXTURE(Fixture, "the touch screen is suspended while the screen is locked")
{
    CreateInput();
    REQUIRE(state.Get<AS::screen_locked>() == true);
    Start();

    WHEN("the screen is touched while locked")
    {
        FORBID_CALL(touch, GetActiveTouchData());
        Touch();

        THEN("nothing is reported")
        {
            CHECK(events.empty());
        }
    }

    WHEN("the button is pressed while locked")
    {
        {
            REQUIRE_CALL(touch, Resume());
            PressButton();
        }

        THEN("the screen is unlocked, and the press is not reported")
        {
            CHECK(state.Get<AS::screen_locked>() == false);
            CHECK(events.empty());
        }

        AND_WHEN("the screen is touched")
        {
            Touch();

            THEN("the touch is reported")
            {
                REQUIRE(events.size() == 1);
                CHECK(events[0].type == EventType::kTouchDown);
                CHECK(events[0].x == 10);
                CHECK(events[0].y == 20);
            }
        }

        AND_WHEN("a finger is moved and released")
        {
            Feed({{.pressed = true, .was_pressed = false, .x = 10, .y = 20},
                  {.pressed = true, .was_pressed = true, .x = 50, .y = 20},
                  {.pressed = false, .was_pressed = true, .x = 50, .y = 20}});

            THEN("it's reported as down, move and up")
            {
                REQUIRE(events.size() == 3);
                CHECK(events[0].type == EventType::kTouchDown);
                CHECK(events[1].type == EventType::kTouchMove);
                CHECK(events[1].x == 50);
                CHECK(events[2].type == EventType::kTouchUp);
            }
        }

        AND_WHEN("the button is pressed again")
        {
            PressButton();

            THEN("the press is reported")
            {
                REQUIRE(events.size() == 2);
                CHECK(events[0].type == EventType::kButtonDown);
                CHECK(events[1].type == EventType::kButtonUp);
            }
        }

        AND_WHEN("the screen is locked again")
        {
            {
                REQUIRE_CALL(touch, Suspend());
                state.Set<AS::screen_locked>(true);
                RunLoopWhileReady();
            }

            THEN("touches are no longer read")
            {
                FORBID_CALL(touch, GetActiveTouchData());
                Touch();
                CHECK(events.empty());
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a touch screen without interrupts is polled only while unlocked")
{
    CreateInput(false);
    Start();

    THEN("it's not polled while locked")
    {
        CHECK(NextWakeupTime() == std::nullopt);
    }

    WHEN("the screen is unlocked")
    {
        REQUIRE_CALL(touch, Resume());
        PressButton();

        THEN("it's polled")
        {
            CHECK(NextWakeupTime() == 50ms);
        }
    }
}

TEST_SUITE_END();
