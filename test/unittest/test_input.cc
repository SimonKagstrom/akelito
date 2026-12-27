#include "hal/mock/mock_gpio.hh"
#include "hal/mock/mock_touch.hh"
#include "input.hh"
#include "mock_event_notifier.hh"
#include "test.hh"
#include "thread_fixture.hh"

#include <vector>

namespace
{

class Fixture : public ThreadFixture
{
public:
    using EventType = hal::IInput::EventType;

    void CreateInput()
    {
        m_button_irq = NAMED_ALLOW_CALL(button, AttachIrqListener(_))
                           .LR_SIDE_EFFECT(on_button = _1)
                           .RETURN(ListenerCookie([]() { /* NOP */ }));
        m_touch_irq = NAMED_ALLOW_CALL(touch, AttachIrqListener(_))
                          .LR_SIDE_EFFECT(on_touch = _1)
                          .RETURN(ListenerCookie([]() { /* NOP */ }));
        // Drained by the read, as by the driver
        m_touch_data = NAMED_ALLOW_CALL(touch, GetActiveTouchData())
                           .LR_SIDE_EFFECT(m_read_data = std::exchange(touch_data, {}))
                           .LR_RETURN(std::span<const hal::ITouch::Data>(m_read_data));

        m_touch_low_power = NAMED_ALLOW_CALL(touch, SetLowPowerMode(_))
                                .LR_SIDE_EFFECT(low_power_mode.push_back(_1));

        if constexpr (!Input::kDoubleTapUnlock)
        {
            // Suspended whenever locked, which the tests for both modes don't expect
            m_touch_suspend = NAMED_ALLOW_CALL(touch, Suspend());
            m_touch_resume = NAMED_ALLOW_CALL(touch, Resume());
        }

        input = std::make_unique<Input>(button, touch, state, post_office);
        SetThread(input.get());
    }

    // The events sent so far, which can be cleared
    std::vector<hal::IInput::Event>& Events()
    {
        m_mailbox->Collect().On<MSG::input_event>(
            [this](auto input_event) { m_events.push_back(input_event->event); });

        return m_events;
    }

    // Starts locked, with the touch screen left on for the double tap
    void Start()
    {
        if constexpr (Input::kDoubleTapUnlock)
        {
            FORBID_CALL(touch, Suspend());
            input->Start("input");
            RunLoopWhileReady();
        }
        else
        {
            REQUIRE_CALL(touch, Suspend());
            input->Start("input");
            RunLoopWhileReady();
        }
    }

    void PressButton()
    {
        on_button(true);
        on_button(false);
        RunLoopWhileReady();
    }

    void SetStandbyMode(bool standby_mode)
    {
        state.Set<AS::standby_mode>(standby_mode);
        RunLoopWhileReady();
    }

    void TurnFaceUp()
    {
        post_office.Send<MSG::turned_face_up>();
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

    void Release()
    {
        Feed({{.pressed = false, .was_pressed = true, .x = 10, .y = 20}});
    }

    void Tap(milliseconds duration = 100ms)
    {
        Touch();
        AdvanceTime(duration);
        Release();
    }

    void DoubleTap()
    {
        Tap();
        AdvanceTime(200ms);
        Tap();
    }

    MockGpio button;
    MockPowerTouch touch;
    ApplicationState state;
    PostOffice<MSG::AllMessages> post_office;

    std::function<void(bool)> on_button;
    std::function<void()> on_touch;
    std::vector<hal::ITouch::Data> touch_data;
    // Each call, in order
    std::vector<bool> low_power_mode;

    std::unique_ptr<Input> input;

private:
    std::unique_ptr<trompeloeil::expectation> m_button_irq;
    std::unique_ptr<trompeloeil::expectation> m_touch_irq;
    std::unique_ptr<trompeloeil::expectation> m_touch_data;
    std::unique_ptr<trompeloeil::expectation> m_touch_low_power;
    std::unique_ptr<trompeloeil::expectation> m_touch_suspend;
    std::unique_ptr<trompeloeil::expectation> m_touch_resume;
    std::vector<hal::ITouch::Data> m_read_data;
    NullEventNotifier m_mailbox_notifier;
    std::unique_ptr<Mailbox<MSG::AllMessages>> m_mailbox {
        post_office.Subscribe<MSG::input_event>(m_mailbox_notifier)};
    std::vector<hal::IInput::Event> m_events;
};

} // namespace

TEST_SUITE_BEGIN("input");

// Only with the double tap
TEST_CASE_FIXTURE(Fixture,
                  "touches are not reported while the screen is locked" *
                      doctest::skip(!Input::kDoubleTapUnlock))
{
    CreateInput();
    REQUIRE(state.Get<AS::screen_locked>() == true);
    Start();

    WHEN("the screen is touched, moved on and released")
    {
        Feed({{.pressed = true, .was_pressed = false, .x = 10, .y = 20},
              {.pressed = true, .was_pressed = true, .x = 50, .y = 20},
              {.pressed = false, .was_pressed = true, .x = 50, .y = 20}});

        THEN("nothing is reported, and the screen stays locked")
        {
            CHECK(Events().empty());
            CHECK(state.Get<AS::screen_locked>() == true);
        }
    }

    WHEN("the button is pressed")
    {
        FORBID_CALL(touch, Resume());
        PressButton();

        THEN("the screen is unlocked, and the press is not reported")
        {
            CHECK(state.Get<AS::screen_locked>() == false);
            CHECK(Events().empty());
        }

        AND_WHEN("the screen is touched")
        {
            Touch();

            THEN("the touch is reported")
            {
                REQUIRE(Events().size() == 1);
                CHECK(Events()[0].type == EventType::kTouchDown);
                CHECK(Events()[0].x == 10);
                CHECK(Events()[0].y == 20);
            }
        }

        AND_WHEN("a finger is moved and released")
        {
            Feed({{.pressed = true, .was_pressed = false, .x = 10, .y = 20},
                  {.pressed = true, .was_pressed = true, .x = 50, .y = 20},
                  {.pressed = false, .was_pressed = true, .x = 50, .y = 20}});

            THEN("it's reported as down, move and up")
            {
                REQUIRE(Events().size() == 3);
                CHECK(Events()[0].type == EventType::kTouchDown);
                CHECK(Events()[1].type == EventType::kTouchMove);
                CHECK(Events()[1].x == 50);
                CHECK(Events()[2].type == EventType::kTouchUp);
            }
        }

        AND_WHEN("the button is pressed again")
        {
            PressButton();

            THEN("the press is reported")
            {
                REQUIRE(Events().size() == 2);
                CHECK(Events()[0].type == EventType::kButtonDown);
                CHECK(Events()[1].type == EventType::kButtonUp);
            }
        }

        AND_WHEN("the screen is locked again")
        {
            FORBID_CALL(touch, Suspend());
            state.Set<AS::screen_locked>(true);
            RunLoopWhileReady();

            THEN("touches are no longer reported")
            {
                Touch();
                CHECK(Events().empty());
            }
        }
    }
}

// Only with the double tap
TEST_CASE_FIXTURE(Fixture,
                  "a double tap unlocks the screen" * doctest::skip(!Input::kDoubleTapUnlock))
{
    CreateInput();
    Start();

    WHEN("the screen is double tapped")
    {
        DoubleTap();

        THEN("the screen is unlocked, and the taps are not reported")
        {
            CHECK(state.Get<AS::screen_locked>() == false);
            CHECK(Events().empty());
        }

        AND_WHEN("the screen is touched")
        {
            Touch();

            THEN("the touch is reported")
            {
                REQUIRE(Events().size() == 1);
                CHECK(Events()[0].type == EventType::kTouchDown);
            }
        }
    }

    WHEN("both taps come in the same batch")
    {
        Feed({{.pressed = true, .was_pressed = false, .x = 10, .y = 20},
              {.pressed = false, .was_pressed = true, .x = 10, .y = 20},
              {.pressed = true, .was_pressed = false, .x = 10, .y = 20},
              {.pressed = false, .was_pressed = true, .x = 10, .y = 20},
              {.pressed = true, .was_pressed = false, .x = 30, .y = 40}});

        THEN("the screen is unlocked, and only the touch after it is reported")
        {
            CHECK(state.Get<AS::screen_locked>() == false);
            REQUIRE(Events().size() == 1);
            CHECK(Events()[0].type == EventType::kTouchDown);
            CHECK(Events()[0].x == 30);
        }
    }

    WHEN("the screen is tapped once")
    {
        Tap();

        THEN("it stays locked")
        {
            CHECK(state.Get<AS::screen_locked>() == true);
        }

        AND_WHEN("it's tapped again after the gap")
        {
            AdvanceTime(Input::kMaxDoubleTapGap + 1ms);
            Tap();

            THEN("it stays locked")
            {
                CHECK(state.Get<AS::screen_locked>() == true);
            }

            AND_WHEN("it's tapped a third time, soon after")
            {
                AdvanceTime(200ms);
                Tap();

                THEN("the last two count as a double tap")
                {
                    CHECK(state.Get<AS::screen_locked>() == false);
                }
            }
        }
    }

    WHEN("the first press is too long for a tap")
    {
        Tap(Input::kMaxTapDuration + 1ms);
        AdvanceTime(200ms);
        Tap();

        THEN("it stays locked")
        {
            CHECK(state.Get<AS::screen_locked>() == true);
        }
    }

    WHEN("the second press is too long for a tap")
    {
        Tap();
        AdvanceTime(200ms);
        Tap(Input::kMaxTapDuration + 1ms);

        THEN("it stays locked")
        {
            CHECK(state.Get<AS::screen_locked>() == true);
        }
    }

    WHEN("a press from before the lock is released, followed by a tap")
    {
        // Unlock, press, and lock while pressed
        PressButton();
        Touch();
        state.Set<AS::screen_locked>(true);
        RunLoopWhileReady();
        Release();
        AdvanceTime(200ms);
        Tap();

        THEN("it stays locked")
        {
            CHECK(state.Get<AS::screen_locked>() == true);
        }
    }

    WHEN("a tap is made before an unlock and a lock")
    {
        Tap();
        PressButton();
        state.Set<AS::screen_locked>(true);
        RunLoopWhileReady();
        AdvanceTime(100ms);
        Tap();

        THEN("it doesn't count towards the double tap")
        {
            CHECK(state.Get<AS::screen_locked>() == true);
        }
    }
}

// Only with the double tap
TEST_CASE_FIXTURE(Fixture,
                  "the touch screen is suspended at night while locked" *
                      doctest::skip(!Input::kDoubleTapUnlock))
{
    CreateInput();
    Start();

    WHEN("standby mode is entered")
    {
        {
            REQUIRE_CALL(touch, Suspend());
            SetStandbyMode(true);
        }

        THEN("touches are not read")
        {
            FORBID_CALL(touch, GetActiveTouchData());
            Touch();
            CHECK(Events().empty());
        }

        AND_WHEN("the button is pressed")
        {
            {
                REQUIRE_CALL(touch, Resume());
                PressButton();
            }

            THEN("the touch screen is used while unlocked")
            {
                Touch();
                REQUIRE(Events().size() == 1);
                CHECK(Events()[0].type == EventType::kTouchDown);
            }

            AND_WHEN("the screen is locked again")
            {
                REQUIRE_CALL(touch, Suspend());
                state.Set<AS::screen_locked>(true);
                RunLoopWhileReady();
            }
        }

        AND_WHEN("the watch is turned to face up")
        {
            FORBID_CALL(touch, Resume());
            TurnFaceUp();

            THEN("a double tap doesn't unlock, also after standby mode")
            {
                DoubleTap();
                CHECK(state.Get<AS::screen_locked>() == true);
                SetStandbyMode(false);
                DoubleTap();
                CHECK(state.Get<AS::screen_locked>() == true);
            }
        }

        AND_WHEN("standby mode is left, and the watch then turned to face up")
        {
            {
                FORBID_CALL(touch, Resume());
                SetStandbyMode(false);
            }
            {
                REQUIRE_CALL(touch, Resume());
                TurnFaceUp();
            }

            THEN("a double tap unlocks again")
            {
                DoubleTap();
                CHECK(state.Get<AS::screen_locked>() == false);
            }
        }

        AND_WHEN("the screen is unlocked elsewhere")
        {
            {
                REQUIRE_CALL(touch, Resume());
                state.Set<AS::screen_locked>(false);
                RunLoopWhileReady();
            }

            THEN("touches are reported")
            {
                Touch();
                REQUIRE(Events().size() == 1);
                CHECK(Events()[0].type == EventType::kTouchDown);
            }
        }
    }
}

// Only with the double tap
TEST_CASE_FIXTURE(Fixture,
                  "the touch screen is suspended a while after the watch was turned to face up" *
                      doctest::skip(!Input::kDoubleTapUnlock))
{
    CreateInput();
    Start();

    WHEN("nothing happens until shortly before the timeout")
    {
        FORBID_CALL(touch, Suspend());
        AdvanceTimeAndRunLoop(Input::kArmedTimeout - 1s);

        THEN("a double tap still unlocks")
        {
            DoubleTap();
            CHECK(state.Get<AS::screen_locked>() == false);
        }
    }

    WHEN("the watch is turned to face up again before the timeout")
    {
        FORBID_CALL(touch, Suspend());
        FORBID_CALL(touch, Resume());
        AdvanceTimeAndRunLoop(Input::kArmedTimeout - 1s);
        TurnFaceUp();

        THEN("the timeout is restarted")
        {
            AdvanceTimeAndRunLoop(Input::kArmedTimeout - 1s);
            DoubleTap();
            CHECK(state.Get<AS::screen_locked>() == false);
        }
    }

    WHEN("the timeout passes")
    {
        {
            REQUIRE_CALL(touch, Suspend());
            AdvanceTimeAndRunLoop(Input::kArmedTimeout);
        }

        THEN("a double tap doesn't unlock")
        {
            FORBID_CALL(touch, GetActiveTouchData());
            DoubleTap();
            CHECK(state.Get<AS::screen_locked>() == true);
        }

        THEN("it stays suspended, with nothing to wake up for")
        {
            FORBID_CALL(touch, Resume());
            AdvanceTimeAndRunLoop(Input::kArmedTimeout * 10);
            CHECK(NextWakeupTime() == std::nullopt);
        }

        AND_WHEN("the watch is turned to face up")
        {
            {
                REQUIRE_CALL(touch, Resume());
                TurnFaceUp();
            }

            THEN("a double tap unlocks")
            {
                DoubleTap();
                CHECK(state.Get<AS::screen_locked>() == false);
            }

            THEN("it's suspended again after the timeout")
            {
                REQUIRE_CALL(touch, Suspend());
                AdvanceTimeAndRunLoop(Input::kArmedTimeout);
            }
        }

        AND_WHEN("the button is pressed")
        {
            {
                REQUIRE_CALL(touch, Resume());
                PressButton();
            }
            CHECK(state.Get<AS::screen_locked>() == false);

            THEN("a double tap unlocks for a while after the screen is locked again")
            {
                {
                    FORBID_CALL(touch, Suspend());
                    AdvanceTimeAndRunLoop(Input::kLockTimeout);
                    REQUIRE(state.Get<AS::screen_locked>() == true);
                }
                REQUIRE_CALL(touch, Suspend());
                AdvanceTimeAndRunLoop(Input::kArmedTimeout);
            }
        }
    }

    WHEN("the watch is turned to face up while unlocked")
    {
        PressButton();
        AdvanceTimeAndRunLoop(Input::kLockTimeout - 1ms);
        TurnFaceUp();

        THEN("it doesn't affect the lock timeout")
        {
            CHECK(state.Get<AS::screen_locked>() == false);
            CHECK(Events().empty());
            AdvanceTimeAndRunLoop(1ms);
            CHECK(state.Get<AS::screen_locked>() == true);
        }
    }
}

// Only with the double tap
TEST_CASE_FIXTURE(Fixture,
                  "the touch screen uses the low-power scan while locked" *
                      doctest::skip(!Input::kDoubleTapUnlock))
{
    CreateInput();
    Start();
    CHECK(low_power_mode == std::vector {true});
    low_power_mode.clear();

    WHEN("the screen is double tapped")
    {
        DoubleTap();

        THEN("the low-power scan is turned off")
        {
            CHECK(low_power_mode == std::vector {false});
        }

        AND_WHEN("the screen is locked again")
        {
            low_power_mode.clear();
            AdvanceTimeAndRunLoop(Input::kLockTimeout);

            THEN("the low-power scan is turned on")
            {
                CHECK(low_power_mode == std::vector {true});
            }
        }
    }

    WHEN("the screen is unlocked with the button")
    {
        PressButton();
        CHECK(low_power_mode == std::vector {false});

        AND_WHEN("the screen is touched and released")
        {
            low_power_mode.clear();
            Tap();

            THEN("turning it off is retried, in case the touch screen was asleep")
            {
                CHECK(low_power_mode == std::vector {false});
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "events while unlocked")
{
    CreateInput();
    Start();

    WHEN("the screen is unlocked elsewhere")
    {
        state.Set<AS::screen_locked>(false);
        RunLoopWhileReady();

        THEN("touches are reported")
        {
            Touch();
            REQUIRE(Events().size() == 1);
            CHECK(Events()[0].type == EventType::kTouchDown);
        }
    }

    WHEN("a finger from before the unlock is released")
    {
        Touch();
        PressButton();
        Release();

        THEN("only the release is reported")
        {
            REQUIRE(Events().size() == 1);
            CHECK(Events()[0].type == EventType::kTouchUp);
        }
    }

    WHEN("the button is pressed while touching")
    {
        PressButton();
        Touch();
        PressButton();

        THEN("both are reported")
        {
            REQUIRE(Events().size() == 3);
            CHECK(Events()[0].type == EventType::kTouchDown);
            CHECK(Events()[1].type == EventType::kButtonDown);
            CHECK(Events()[2].type == EventType::kButtonUp);
        }

        AND_WHEN("the finger is released")
        {
            Release();

            THEN("the release is reported")
            {
                REQUIRE(Events().size() == 4);
                CHECK(Events()[3].type == EventType::kTouchUp);
            }
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the screen is locked after a timeout without input")
{
    CreateInput();
    Start();
    PressButton();
    REQUIRE(state.Get<AS::screen_locked>() == false);

    WHEN("nothing happens")
    {
        AdvanceTimeAndRunLoop(Input::kLockTimeout - 1ms);
        CHECK(state.Get<AS::screen_locked>() == false);

        THEN("the screen is locked at the timeout")
        {
            AdvanceTimeAndRunLoop(1ms);
            CHECK(state.Get<AS::screen_locked>() == true);
        }
    }

    WHEN("the button is pressed before the timeout")
    {
        AdvanceTimeAndRunLoop(Input::kLockTimeout - 1s);
        PressButton();
        AdvanceTimeAndRunLoop(Input::kLockTimeout - 1ms);

        THEN("the timeout is restarted")
        {
            CHECK(state.Get<AS::screen_locked>() == false);
            AdvanceTimeAndRunLoop(1ms);
            CHECK(state.Get<AS::screen_locked>() == true);
        }
    }

    WHEN("a finger is held on the screen past the timeout")
    {
        Touch();
        AdvanceTimeAndRunLoop(Input::kLockTimeout * 2);

        THEN("the screen stays unlocked")
        {
            CHECK(state.Get<AS::screen_locked>() == false);
        }

        AND_WHEN("it's released")
        {
            Release();
            AdvanceTimeAndRunLoop(Input::kLockTimeout - 1ms);

            THEN("the timeout starts from the release")
            {
                CHECK(state.Get<AS::screen_locked>() == false);
                AdvanceTimeAndRunLoop(1ms);
                CHECK(state.Get<AS::screen_locked>() == true);
            }
        }
    }

    WHEN("the button is held past the timeout")
    {
        on_button(true);
        RunLoopWhileReady();
        // Less than kResetHoldTime
        AdvanceTimeAndRunLoop(Input::kLockTimeout + 1s);

        THEN("the screen stays unlocked")
        {
            CHECK(state.Get<AS::screen_locked>() == false);
        }

        AND_WHEN("it's released")
        {
            on_button(false);
            RunLoopWhileReady();
            AdvanceTimeAndRunLoop(Input::kLockTimeout - 1ms);

            THEN("the timeout starts from the release")
            {
                CHECK(state.Get<AS::screen_locked>() == false);
                AdvanceTimeAndRunLoop(1ms);
                CHECK(state.Get<AS::screen_locked>() == true);
            }
        }
    }

    WHEN("the button is clicked while a finger is held")
    {
        Touch();
        PressButton();
        AdvanceTimeAndRunLoop(Input::kLockTimeout * 2);

        THEN("the screen stays unlocked until the finger is released")
        {
            CHECK(state.Get<AS::screen_locked>() == false);
            Release();
            AdvanceTimeAndRunLoop(Input::kLockTimeout);
            CHECK(state.Get<AS::screen_locked>() == true);
        }
    }

    WHEN("the screen is locked elsewhere while a finger is down")
    {
        Touch();
        state.Set<AS::screen_locked>(true);
        RunLoopWhileReady();

        THEN("the rest of the touch is not reported")
        {
            Events().clear();
            Release();
            CHECK(Events().empty());
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "holding the button resets the watch")
{
    auto kernel = os::detail::GetKernelMock();

    CreateInput();
    Start();

    auto hold_button = [this]() {
        on_button(true);
        RunLoopWhileReady();
        AdvanceTimeAndRunLoop(Input::kResetHoldTime - 1ms);
    };

    WHEN("the button is held while the screen is locked")
    {
        {
            FORBID_CALL(*kernel, ResetDevice());
            hold_button();
        }

        THEN("the watch is reset after the hold time")
        {
            REQUIRE_CALL(*kernel, ResetDevice());
            AdvanceTimeAndRunLoop(1ms);
        }

        AND_WHEN("it's released just before")
        {
            on_button(false);
            RunLoopWhileReady();

            THEN("the watch is not reset")
            {
                FORBID_CALL(*kernel, ResetDevice());
                AdvanceTimeAndRunLoop(Input::kResetHoldTime * 2);
            }

            AND_WHEN("it's pressed again")
            {
                {
                    FORBID_CALL(*kernel, ResetDevice());
                    hold_button();
                }

                THEN("the time starts over")
                {
                    REQUIRE_CALL(*kernel, ResetDevice());
                    AdvanceTimeAndRunLoop(1ms);
                }
            }
        }
    }

    WHEN("the button is held while the screen is unlocked")
    {
        PressButton();
        REQUIRE(state.Get<AS::screen_locked>() == false);
        {
            FORBID_CALL(*kernel, ResetDevice());
            hold_button();
        }

        THEN("the watch is reset after the hold time")
        {
            REQUIRE_CALL(*kernel, ResetDevice());
            AdvanceTimeAndRunLoop(1ms);
        }
    }
}

// Only without the double tap
TEST_CASE_FIXTURE(Fixture,
                  "only the button unlocks without the double tap" *
                      doctest::skip(Input::kDoubleTapUnlock))
{
    CreateInput();
    Start();

    WHEN("the watch is turned to face up, and double tapped")
    {
        FORBID_CALL(touch, Resume());
        TurnFaceUp();
        DoubleTap();

        THEN("it stays locked")
        {
            CHECK(state.Get<AS::screen_locked>() == true);
            CHECK(state.Get<AS::screen_touch_unlock_armed>() == false);
        }
    }

    WHEN("the button is pressed")
    {
        {
            REQUIRE_CALL(touch, Resume());
            PressButton();
        }

        THEN("it's unlocked, with the touch screen on")
        {
            CHECK(state.Get<AS::screen_locked>() == false);
            Touch();
            REQUIRE(Events().size() == 1);
            CHECK(Events()[0].type == EventType::kTouchDown);
        }

        AND_WHEN("the screen is locked by the timeout")
        {
            REQUIRE_CALL(touch, Suspend());
            AdvanceTimeAndRunLoop(Input::kLockTimeout);
            CHECK(state.Get<AS::screen_locked>() == true);
        }
    }
}

TEST_SUITE_END();
