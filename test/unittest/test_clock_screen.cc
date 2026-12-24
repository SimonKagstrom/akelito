#include "i_display_properties.hh"
#include "icons_font_symbols.hh"
#include "mock_time.hh"
#include "screen_labels.hh"
#include "screens/clock_screen.hh"
#include "screens/hourly_histogram_screen.hh"
#include "test.hh"
#include "ui_display.hh"

#include <array>

using namespace icons_font_symbols;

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

        display = ui::CreateRowDisplay(row_display, buffer, kWidth, kHeight);
        screen = std::make_unique<ClockScreen>(
            display, navigator, state, std::span<const DebugHistogram> {});
        screen->Activate();
    }

    ~Fixture()
    {
        lv_screen_load(ui::CreateScreen(display));
        screen = nullptr;
        lv_display_delete(display);
    }

    bool Shows(std::string_view text)
    {
        (void)screen->Update();

        return ShowsLabel(lv_display_get_screen_active(display), text);
    }

    void SetWeather()
    {
        Weather weather {};
        weather.valid = true;
        weather.condition = WeatherCondition::kRain;
        weather.temperature = 7;
        state.Set<AS::weather>(weather);
    }

    NoDisplay row_display;
    alignas(LV_DRAW_BUF_ALIGN) std::array<uint16_t, kWidth * 16> buffer {};
    NoNavigator navigator;
    ApplicationState state;
    lv_display_t* display {nullptr};
    std::unique_ptr<IScreen> screen;
};

constexpr auto kWeatherText = "7°C, 0.0 m/s";

} // namespace

TEST_SUITE_BEGIN("clock_screen");

TEST_CASE_FIXTURE(Fixture, "the GPS status replaces the weather icon")
{
    SetWeather();
    CHECK(Shows(kRainy));
    CHECK(Shows(kWeatherText));

    state.Set<AS::gps::enabled>(true);
    // Silent until the GPS sends something
    CHECK(Shows(kWrongLocation));
    CHECK_FALSE(Shows(kRainy));
    CHECK(Shows(kWeatherText));

    state.Set<AS::gps::status>(GpsStatus::kNoFix);
    CHECK(Shows(kNotListedLocation));
    CHECK_FALSE(Shows(kWrongLocation));

    state.Set<AS::gps::status>(GpsStatus::kPositionValid);
    CHECK(Shows(kLocationOn));
    CHECK_FALSE(Shows(kNotListedLocation));

    WHEN("there's a call")
    {
        state.Set<AS::call_ongoing>(true);

        THEN("only the call is shown")
        {
            CHECK(Shows(kCall));
            CHECK_FALSE(Shows(kLocationOn));
        }
    }

    WHEN("the GPS is turned off")
    {
        state.Set<AS::gps::enabled>(false);

        THEN("the weather is back")
        {
            CHECK(Shows(kRainy));
            CHECK_FALSE(Shows(kLocationOn));
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the GPS status is shown without any weather")
{
    CHECK_FALSE(Shows(kWrongLocation));

    state.Set<AS::gps::enabled>(true);
    CHECK(Shows(kWrongLocation));

    state.Set<AS::gps::enabled>(false);
    CHECK_FALSE(Shows(kWrongLocation));
}

TEST_SUITE_END();
