#include "hal/mock/mock_ota_updater.hh"
#include "i_display_properties.hh"
#include "mock_time.hh"
#include "screen_labels.hh"
#include "screens/update_screen.hh"
#include "test.hh"
#include "timer_manager.hh"
#include "ui_display.hh"

#include <array>
#include <memory>

namespace
{

using EventType = hal::IInput::EventType;

constexpr int kWidth = hal::GetDisplayExtents().width;
constexpr int kHeight = hal::GetDisplayExtents().height;
constexpr auto kInstructions = "Send it";
// The first words
constexpr auto kSomeProgress = 10;
// Longer than the bar animations
constexpr auto kSettleTime = 500ms;

class NoDisplay final : public hal::IRowDisplay
{
public:
    void WriteRgb565Rows(uint16_t, uint16_t, const uint16_t*) final
    {
    }

    void WriteRgb111Rows(uint16_t, uint16_t, const uint8_t*) final
    {
    }

    void ShiftRows(uint16_t, uint16_t, int16_t) final
    {
    }

    void Flip() final
    {
    }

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
        // As the user interface does
        state.Set<AS::ota::active>(true);

        display = ui::CreateRowDisplay(no_display, buffer, kWidth, kHeight);
        screen = std::make_unique<UpdateScreen>(display, navigator, timers, state, updater);

        ALLOW_CALL(updater, GetInstructions()).RETURN(kInstructions);
        screen->Activate();
        Run(100ms);
    }

    ~Fixture()
    {
        lv_screen_load(ui::CreateScreen(display));
        screen = nullptr;
        lv_display_delete(display);
        lv_tick_set_cb(nullptr);
    }

    // Like the user interface thread
    void Run(milliseconds time)
    {
        constexpr auto kStep = 10ms;

        for (auto t = 0ms; t < time; t += kStep)
        {
            AdvanceTime(kStep);
            (void)screen->Update();
            lv_refr_now(display);
            lv_timer_handler();
            timers.Expire();
        }
    }

    void SetProgress(uint8_t progress)
    {
        state.Set<AS::ota::progress>(progress);
        Run(10ms);
    }

    void Touch(EventType type, uint16_t x)
    {
        screen->HandleInput({.type = type, .x = x, .y = 10});
        Run(10ms);
    }

    // Without waiting for it to slide out
    void DragBarOut()
    {
        Touch(EventType::kTouchDown, kWidth - 10);
        Touch(EventType::kTouchMove, kWidth / 4);
        Touch(EventType::kTouchUp, kWidth / 4);
    }

    bool Shows(std::string_view text)
    {
        return ShowsLabel(lv_display_get_screen_active(display), text);
    }

    NoDisplay no_display;
    alignas(LV_DRAW_BUF_ALIGN) std::array<uint16_t, kWidth * 16> buffer {};
    NoNavigator navigator;
    ApplicationState state;
    os::TimerManager timers {m_sem};
    MockOtaUpdater updater;
    lv_display_t* display {nullptr};
    std::unique_ptr<IScreen> screen;
};

} // namespace

TEST_SUITE_BEGIN("update_screen");

TEST_CASE_FIXTURE(Fixture, "the instructions are shown until the upload has started")
{
    CHECK(Shows("OTA update"));
    CHECK(Shows(kInstructions));

    SetProgress(kSomeProgress);
    CHECK_FALSE(Shows("OTA update"));
    CHECK_FALSE(Shows(kInstructions));
    CHECK(Shows("Als Gregor"));

    // Stopped
    SetProgress(0);
    CHECK(Shows("OTA update"));
    CHECK(Shows(kInstructions));
    CHECK_FALSE(Shows("Als Gregor"));
}

TEST_CASE_FIXTURE(Fixture, "updates can be cancelled until the upload has started")
{
    WHEN("the bar is dragged out")
    {
        DragBarOut();

        THEN("updates are no longer accepted")
        {
            Run(kSettleTime);
            CHECK_FALSE(state.Get<AS::ota::active>());
        }

        AND_WHEN("the upload starts while it slides out")
        {
            REQUIRE(state.Get<AS::ota::active>());
            SetProgress(kSomeProgress);

            THEN("the update continues")
            {
                Run(kSettleTime);
                CHECK(state.Get<AS::ota::active>());
            }
        }
    }

    WHEN("it's dragged out during the upload")
    {
        SetProgress(kSomeProgress);
        DragBarOut();

        THEN("the update continues")
        {
            Run(kSettleTime);
            CHECK(state.Get<AS::ota::active>());
        }
    }
}

TEST_SUITE_END();
