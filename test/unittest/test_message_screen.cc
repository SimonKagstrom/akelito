#include "header_dragger.hh"
#include "i_display_properties.hh"
#include "mock_time.hh"
#include "screens/message_screen.hh"
#include "test.hh"
#include "timer_manager.hh"
#include "ui_display.hh"

#include <algorithm>
#include <array>
#include <vector>

namespace
{

using EventType = hal::IInput::EventType;

constexpr int kWidth = hal::GetDisplayExtents().width;
constexpr int kHeight = hal::GetDisplayExtents().height;
constexpr auto kStartX = kWidth - 10;
constexpr auto kHeaderY = 10;
constexpr auto kBodyY = 100;
constexpr auto kDismiss = HeaderDragger::kDismissOffset;
// Longer than all bar animations
constexpr auto kSettleTime = 500ms;

class FrameBuffer final : public hal::IRowDisplay
{
public:
    void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) final
    {
        REQUIRE(y + height <= kHeight);
        std::copy_n(rgb565, height * kWidth, pixels.begin() + y * kWidth);
    }

    void WriteRgb111Rows(uint16_t, uint16_t, const uint8_t*) final
    {
        FAIL("Not used");
    }

    void ShiftRows(uint16_t, uint16_t, int16_t) final
    {
        FAIL("The body fits, so it's not scrolled");
    }

    void Flip() final
    {
    }

    std::vector<uint16_t> pixels = std::vector<uint16_t>(kWidth * kHeight);

private:
    void SetActive(bool) final
    {
    }
};

class NoNavigator final : public IScreenNavigator
{
public:
    void Push(IScreen&) final
    {
    }

    void Pop() final
    {
    }
};

class Fixture : public TimeFixture
{
public:
    Fixture()
    {
        if (!lv_is_initialized())
        {
            lv_init();
        }
        lv_tick_set_cb([]() { return static_cast<uint32_t>(os::GetTimeStamp().count()); });

        state.Set<AS::screen_locked>(false);

        display = ui::CreateRowDisplay(frame, buffer, kWidth, kHeight);
        message_screen =
            std::make_unique<MessageScreen>(display, navigator, timers, state, [this](uint32_t id) {
                dismissed.push_back(id);
                // Like the user interface does
                std::erase_if(messages, [id](const auto& m) { return m.id == id; });
                message_screen->SetMessages(messages);
            });

        messages = {{1, "SMS", "First", "Body"}, {2, "SMS", "Second", "Body"}};
        message_screen->SetMessages(messages);
        Screen().Activate();
        Run(100ms);
        REQUIRE(BarWidth() == kWidth);
    }

    ~Fixture()
    {
        lv_screen_load(ui::CreateScreen(display));
        message_screen = nullptr;
        lv_display_delete(display);
        lv_tick_set_cb(nullptr);
    }

    IScreen& Screen()
    {
        return *message_screen;
    }

    // Like the user interface thread
    void Run(milliseconds time)
    {
        constexpr auto kStep = 10ms;

        for (auto t = 0ms; t < time; t += kStep)
        {
            AdvanceTime(kStep);
            (void)Screen().Update();
            lv_refr_now(display);
            lv_timer_handler();
            min_width = std::min(min_width, BarWidth());
            timers.Expire();
        }
    }

    void Touch(EventType type, int x, int y)
    {
        Screen().HandleInput(
            {.type = type, .x = static_cast<uint16_t>(x), .y = static_cast<uint16_t>(y)});
        Run(10ms);
    }

    // Without releasing it
    void Drag(int distance, int y = kHeaderY)
    {
        Touch(EventType::kTouchDown, kStartX, y);
        Touch(EventType::kTouchMove, kStartX - distance, y);
    }

    void Swipe(int distance, int y = kHeaderY)
    {
        Drag(distance, y);
        Touch(EventType::kTouchUp, kStartX - distance, y);
    }

    // The bar starts at the left edge or outside of it, and the rest of the row is black
    int BarWidth() const
    {
        const auto row = frame.pixels.begin();

        return kWidth - std::count(row, row + kWidth, 0);
    }

    FrameBuffer frame;
    alignas(LV_DRAW_BUF_ALIGN) std::array<uint16_t, kWidth * 16> buffer {};
    NoNavigator navigator;
    ApplicationState state;
    os::TimerManager timers {m_sem};
    lv_display_t* display {nullptr};
    std::vector<MSG::message> messages;
    std::vector<uint32_t> dismissed;
    std::unique_ptr<MessageScreen> message_screen;
    // The furthest out that the bar has been
    int min_width {kWidth};
};

} // namespace

TEST_SUITE_BEGIN("message_screen");

TEST_CASE_FIXTURE(Fixture, "dragging the bar reveals black behind it")
{
    Drag(30);
    CHECK(BarWidth() == kWidth - 30);

    WHEN("it's released before the limit")
    {
        Touch(EventType::kTouchUp, kStartX - 30, kHeaderY);
        Run(kSettleTime);

        THEN("it slides back, and the message is kept")
        {
            CHECK(BarWidth() == kWidth);
            CHECK(dismissed.empty());
        }
    }

    WHEN("it's grabbed again while sliding back")
    {
        Touch(EventType::kTouchUp, kStartX - 30, kHeaderY);
        Run(30ms);
        Drag(20);
        Run(kSettleTime);

        THEN("it follows the finger")
        {
            CHECK(BarWidth() == kWidth - 20);
        }
    }

    WHEN("the screen is locked")
    {
        state.Set<AS::screen_locked>(true);
        Run(kSettleTime);

        THEN("it slides back")
        {
            CHECK(BarWidth() == kWidth);
            CHECK(dismissed.empty());
        }
    }

    WHEN("another screen is shown on top")
    {
        Screen().Deactivate();
        Run(kSettleTime);

        THEN("it's back, and the rest of the touch is ignored")
        {
            CHECK(BarWidth() == kWidth);
            Touch(EventType::kTouchUp, 0, kHeaderY);
            Run(kSettleTime);
            CHECK(dismissed.empty());
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "dragging the bar out dismisses the message")
{
    Swipe(kDismiss);
    CHECK(dismissed.empty());

    WHEN("it has slid out")
    {
        Run(kSettleTime);

        THEN("only the newest message is dismissed, and the next is shown")
        {
            CHECK(dismissed == std::vector<uint32_t> {2});
            CHECK(min_width == 0);
            CHECK(BarWidth() == kWidth);
        }
        AND_THEN("the next can be dismissed as well")
        {
            Swipe(kDismiss);
            Run(kSettleTime);
            CHECK(dismissed == std::vector<uint32_t> {2, 1});

            // No message
            Swipe(kDismiss);
            Run(kSettleTime);
            CHECK(dismissed.size() == 2);
        }
    }

    WHEN("it's touched while sliding out")
    {
        Swipe(5);
        Run(kSettleTime);

        THEN("it's still dismissed")
        {
            CHECK(dismissed == std::vector<uint32_t> {2});
        }
    }

    WHEN("a new message arrives while sliding out")
    {
        messages.push_back({3, "SMS", "Third", "Body"});
        message_screen->SetMessages(messages);
        Run(kSettleTime);

        THEN("the new one is shown, and nothing is dismissed")
        {
            CHECK(dismissed.empty());
            CHECK(BarWidth() == kWidth);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the bar is nudged to show that it can be dragged")
{
    auto nudged = false;

    SUBCASE("on a tap on the bar")
    {
        Swipe(0);
        nudged = true;
    }
    SUBCASE("on dragging the bar to the right")
    {
        Swipe(-9);
        nudged = true;
    }
    SUBCASE("on a swipe to the left on the body")
    {
        Swipe(100, kBodyY);
        nudged = true;
    }
    SUBCASE("but not on a tap on the body")
    {
        Swipe(0, kBodyY);
    }

    Run(kSettleTime);

    // At most 12 pixels, but the refresh might miss the last ones
    CHECK((min_width < kWidth - 5) == nudged);
    CHECK(min_width >= kWidth - 12);
    CHECK(BarWidth() == kWidth);
    CHECK(dismissed.empty());
}

TEST_SUITE_END();
