#include "demo_app.hh"

namespace
{

constexpr auto kSecondsPerDay = 24 * 60 * 60;

// Each condition for two minutes (seconds in demo mode)
constexpr auto kWeatherConditionSeconds = 2 * 60;

} // namespace

DemoApp::DemoApp(ApplicationState& state)
    : m_state(state)
    , m_state_listener(m_state.AttachListener<AS::demo_mode>(*this))
    , m_state_cache(m_state)
{
}

std::optional<milliseconds>
DemoApp::OnActivation()
{
    m_state_cache.Pull().OnChangedValue<AS::demo_mode>([this](auto, auto active) {
        if (!active)
        {
            m_minute_timer = nullptr;
            return;
        }

        SetTime();
        m_minute_timer = StartTimer(kMinuteInterval, [this]() {
            m_utc += 60;
            SetTime();

            return kMinuteInterval;
        });
    });

    return std::nullopt;
}

void
DemoApp::SetTime()
{
    // Without kUnknown
    constexpr auto kConditions = static_cast<uint32_t>(WeatherCondition::kValueCount) - 1;
    const auto midnight = m_utc - m_utc % kSecondsPerDay;

    Weather weather {};
    weather.valid = true;
    weather.updated = m_utc;
    weather.location = "Göteborg";
    weather.condition =
        static_cast<WeatherCondition>(1 + (m_utc / kWeatherConditionSeconds) % kConditions);
    weather.temperature = -23;
    // Given in km/h, so convert a m/s value
    weather.wind_speed = (11.9f * 60 * 60) / 1000.0f;
    // A Swedish winter day
    weather.sunrise = midnight + 8 * 3600 + 30 * 60;
    weather.sunset = midnight + 15 * 3600;

    auto qw = m_state.CheckoutQueuedWriter<AS::clock, AS::weather>();
    qw.Set<AS::clock>(m_utc);
    qw.Set<AS::weather>(std::move(weather));
}
