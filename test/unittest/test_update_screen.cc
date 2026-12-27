#include "hal/mock/mock_ota_updater.hh"
#include "i_display_properties.hh"
#include "mock_time.hh"
#include "screens/update_screen.hh"
#include "test.hh"
#include "ui_display.hh"

#include <array>
#include <memory>

namespace
{

constexpr int kWidth = hal::GetDisplayExtents().width;
constexpr int kHeight = hal::GetDisplayExtents().height;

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

        display = ui::CreateRowDisplay(no_display, buffer, kWidth, kHeight);
        screen = std::make_unique<UpdateScreen>(display, navigator, state, updater);
    }

    ~Fixture()
    {
        lv_screen_load(ui::CreateScreen(display));
        screen = nullptr;
        lv_display_delete(display);
    }

    void Show()
    {
        ALLOW_CALL(updater, GetInstructions()).RETURN("");
        screen->Activate();
    }

    NoDisplay no_display;
    alignas(LV_DRAW_BUF_ALIGN) std::array<uint16_t, kWidth * 16> buffer {};
    NoNavigator navigator;
    ApplicationState state;
    MockOtaUpdater updater;
    lv_display_t* display {nullptr};
    std::unique_ptr<IScreen> screen;
};

} // namespace

TEST_SUITE_BEGIN("update_screen");

TEST_CASE_FIXTURE(Fixture, "updates are accepted once the update screen is shown")
{
    CHECK_FALSE(state.Get<AS::ota::active>());

    Show();
    CHECK(state.Get<AS::ota::active>());
}

TEST_SUITE_END();
