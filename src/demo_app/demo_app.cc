#include "demo_app.hh"

#include "position_offset.hh"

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

// Vasastan is fairly flat
constexpr auto kAltitude = 25.0f;
constexpr auto kHdop = 1.0f;

// Around some blocks in Stockholm, almost 5 km. From radbuzz
constexpr auto kRoute = std::array {
    GpsPosition {59.344488f, 18.048003f}, // Heimdalsgatan
    GpsPosition {59.344927f, 18.047580f}, // Frejgatan
    GpsPosition {59.343039f, 18.040212f}, // Karlbergsvägen
    GpsPosition {59.342721f, 18.040189f}, // Birkagatan
    GpsPosition {59.342533f, 18.036355f}, // Rörstrandsgatan
    GpsPosition {59.339904f, 18.034565f},
    GpsPosition {59.339493f, 18.037147f}, // Odengatan
    GpsPosition {59.341582f, 18.045720f}, // Dalagatan
    GpsPosition {59.336233f, 18.051008f}, // Kammakargatan
    GpsPosition {59.338762f, 18.060566f}, // Sveavägen
    GpsPosition {59.341447f, 18.057952f}, // Kungstensgatan
    GpsPosition {59.342522f, 18.062008f}, // Tulegatan
    GpsPosition {59.345770f, 18.058848f}, // Surbrunnsgatan
    GpsPosition {59.343587f, 18.050356f}, // Norrtullsgatan
    GpsPosition {59.344320f, 18.049578f}, // Vidargatan
    GpsPosition {59.344036f, 18.048446f}, // Heimdalsgatan
};

} // namespace

DemoApp::DemoApp(ApplicationState& state, PostOffice<MSG::AllMessages>& post_office)
    : m_state(state)
    , m_mailbox(post_office.Subscribe<MSG::demo_navigation>(*this))
    , m_state_listener(m_state.AttachListener<AS::demo_mode, AS::gps::enabled>(*this))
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
        StartMinuteTimer();
    });

    UpdateNavigation();
    UpdateGps();

    return std::nullopt;
}

void
DemoApp::StartMinuteTimer()
{
    m_minute_timer = StartTimer(kMinuteInterval, [this]() {
        m_utc += 60;
        SetTime();

        return kMinuteInterval;
    });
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
        if (m_demo_mode)
        {
            StartMinuteTimer();
        }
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
    constexpr auto kKnotsPerMeterPerSecond = 1.943844f;
    constexpr auto kDegreesPerRadian = 180.0f / std::numbers::pi_v<float>;
    constexpr auto kSeconds = std::chrono::duration<float>(kGpsInterval).count();

    // From -0.1 to 0.1 m/s
    const auto speed_change = (static_cast<int>(m_random() % 21) - 10) / 100.0f;
    m_speed = std::clamp(m_speed + speed_change, kMinimumSpeed, kMaximumSpeed);
    m_meters_from_point += m_speed * kSeconds;

    auto from = kRoute[m_route_index];
    auto to = kRoute[(m_route_index + 1) % kRoute.size()];
    auto length = MetersBetween(from, to);
    while (m_meters_from_point >= length)
    {
        m_meters_from_point -= length;
        m_route_index = (m_route_index + 1) % kRoute.size();

        from = to;
        to = kRoute[(m_route_index + 1) % kRoute.size()];
        length = MetersBetween(from, to);
    }

    const auto part = m_meters_from_point / length;
    const auto direction = OffsetBetween(from, to);
    const auto heading = std::atan2(direction.east, direction.north) * kDegreesPerRadian;

    // The clock handler sets the clock from this
    m_minute_timer = nullptr;
    m_utc += kGpsInterval.count();

    auto qw = m_state.CheckoutQueuedWriter<AS::gps::status, AS::gps::utc, AS::gps::position>();
    qw.Set<AS::gps::position>(GpsData {
        .position = {from.latitude + (to.latitude - from.latitude) * part,
                     from.longitude + (to.longitude - from.longitude) * part},
        .speed = m_speed * kKnotsPerMeterPerSecond,
        .heading = heading < 0 ? heading + 360.0f : heading,
        .altitude = kAltitude,
        .hdop = kHdop,
    });
    qw.Set<AS::gps::utc>(m_utc);
    qw.Set<AS::gps::status>(GpsStatus::kPositionValid);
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
