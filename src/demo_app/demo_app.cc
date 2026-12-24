#include "demo_app.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

namespace
{

constexpr auto kSecondsPerDay = 24 * 60 * 60;

// Each condition for two minutes (seconds in demo mode)
constexpr auto kWeatherConditionSeconds = 2 * 60;

constexpr auto kStreets = std::array<std::string_view, 4> {
    "Larsmässgatan",
    "Brittmässgatan",
    "Willy-Andreas Allee",
    "Mariehemsvägen",
};

} // namespace

DemoApp::DemoApp(ApplicationState& state, PostOffice<MSG::AllMessages>& post_office)
    : m_state(state)
    , m_mailbox(post_office.Subscribe<MSG::demo_navigation>(*this))
    , m_state_listener(m_state.AttachListener<AS::demo_mode, AS::gps::enabled, AS::workout::state>(*this))
    , m_state_cache(m_state)
{
}

std::optional<milliseconds>
DemoApp::OnActivation()
{
    m_mailbox->Collect().On<MSG::demo_navigation>(
        [this](const MSG::demo_navigation& msg) { m_navigation_started = msg.active; });

    m_state_cache.Pull().OnChangedValue<AS::demo_mode>([this](auto, auto active) {
        m_demo_mode = active;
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

    UpdateNavigation();
    UpdateGps();
    UpdateWorkout();

    return std::nullopt;
}

void
DemoApp::UpdateGps()
{
    const auto on = m_demo_mode && m_state.Get<AS::gps::enabled>();

    if (on == m_gps_on)
    {
        return;
    }
    m_gps_on = on;

    if (!on)
    {
        m_gps_timer = nullptr;
        m_state.Set<AS::gps::status>(GpsStatus::kSilent);
        return;
    }

    m_state.Set<AS::gps::status>(GpsStatus::kNoFix);
    m_gps_timer = StartTimer(kGpsFixTime, [this]() {
        StepGps();

        return kGpsInterval;
    });
}

void
DemoApp::StepGps()
{
    constexpr auto kRadius = 100.0f;
    constexpr auto kMetersPerDegree = 111320.0f;
    constexpr auto kPi = std::numbers::pi_v<float>;
    constexpr auto kKnotsPerMeterPerSecond = 1.943844f;
    // Slottsskogen, Göteborg
    constexpr GpsPosition kCenter {57.6850f, 11.9430f};

    // Clockwise from the north, so the heading is 90 degrees ahead
    m_gps_angle = std::fmod(m_gps_angle + kMetersPerSecond / kRadius, 2 * kPi);

    const auto north = kRadius * std::cos(m_gps_angle);
    const auto east = kRadius * std::sin(m_gps_angle);
    const auto degrees_per_radian = 180.0f / kPi;
    const auto meters_per_longitude =
        kMetersPerDegree * std::cos(kCenter.latitude / degrees_per_radian);

    auto qw = m_state.CheckoutQueuedWriter<AS::gps::status, AS::position>();
    qw.Set<AS::position>(GpsData {
        .position = {kCenter.latitude + north / kMetersPerDegree,
                     kCenter.longitude + east / meters_per_longitude},
        .speed = kMetersPerSecond * kKnotsPerMeterPerSecond,
        .heading = std::fmod(m_gps_angle * degrees_per_radian + 90.0f, 360.0f),
    });
    qw.Set<AS::gps::status>(GpsStatus::kPositionValid);
}

void
DemoApp::UpdateWorkout()
{
    const auto state = m_demo_mode ? m_state.Get<AS::workout::state>() : WorkoutState::kOff;
    const auto in_workout = state != WorkoutState::kOff;

    if (in_workout && !m_in_workout)
    {
        // A new one
        auto qw = m_state.CheckoutQueuedWriter<AS::workout::distance,
                                               AS::workout::time,
                                               AS::workout::pace>();
        qw.Set<AS::workout::distance>(0);
        qw.Set<AS::workout::time>(0);
        qw.Set<AS::workout::pace>(0);
    }
    m_in_workout = in_workout;

    if (state != WorkoutState::kRunning)
    {
        m_workout_timer = nullptr;
    }
    else if (!m_workout_timer)
    {
        m_workout_timer = StartTimer(kWorkoutInterval, [this]() {
            StepWorkout();

            return kWorkoutInterval;
        });
    }
}

void
DemoApp::StepWorkout()
{
    auto qw = m_state.CheckoutQueuedWriter<AS::workout::distance,
                                           AS::workout::time,
                                           AS::workout::pace>();

    qw.Set<AS::workout::distance>(m_state.Get<AS::workout::distance>() + kMetersPerSecond);
    qw.Set<AS::workout::time>(m_state.Get<AS::workout::time>() + 1);
    // Varies a bit
    qw.Set<AS::workout::pace>(1000 / kMetersPerSecond - 5 + m_random() % 10);
}

void
DemoApp::UpdateNavigation()
{
    const auto run = m_demo_mode && m_navigation_started;

    if (run && !m_navigation_timer)
    {
        // A new turn when started
        m_distance_to_turn = 0;
        StepNavigation();
        m_navigation_timer = StartTimer(kNavigationInterval, [this]() {
            StepNavigation();

            return kNavigationInterval;
        });
    }
    else if (!run && m_navigation_timer)
    {
        m_navigation_timer = nullptr;
        m_state.Set<AS::navigation::active>(false);
    }
}

void
DemoApp::StepNavigation()
{
    if (m_distance_to_turn == 0)
    {
        // Without kNone
        constexpr auto kSymbols = static_cast<uint32_t>(TurnSymbol::kValueCount) - 1;

        auto symbol = static_cast<TurnSymbol>(1 + m_random() % kSymbols);
        m_distance_to_turn = 1 + m_random() % kMaxTurnDistance;

        auto qw = m_state.CheckoutQueuedWriter<AS::navigation::active,
                                               AS::navigation::turn_symbol,
                                               AS::navigation::next_street,
                                               AS::navigation::distance_to_next>();
        qw.Set<AS::navigation::active>(true);
        qw.Set<AS::navigation::turn_symbol>(symbol);
        qw.Set<AS::navigation::next_street>(std::string(kStreets[m_random() % kStreets.size()]));
        qw.Set<AS::navigation::distance_to_next>(m_distance_to_turn);

        return;
    }

    m_distance_to_turn -= std::min(m_distance_to_turn, kNavigationStep);
    m_state.Set<AS::navigation::distance_to_next>(m_distance_to_turn);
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
