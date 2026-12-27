#include "casic.hh"
#include "gps_reader.hh"
#include "job_pool_thread.hh"
#include "test.hh"
#include "thread_fixture.hh"

#include <algorithm>
#include <deque>
#include <fmt/format.h>
#include <string>
#include <vector>

namespace
{

// 2026-12-24 12:35:19
constexpr uint32_t kUtc = 1798115719;

std::string
Sentence(std::string_view content)
{
    uint8_t checksum = 0;
    for (auto c : content)
    {
        checksum ^= static_cast<uint8_t>(c);
    }

    return fmt::format("${}*{:02X}\r\n", content, checksum);
}

const auto kRmc = Sentence("GNRMC,123519.00,A,5741.100,N,01156.580,E,5.8,084.4,241226,,,A");
const auto kRmcStandingStill = Sentence("GNRMC,123520.00,A,5741.100,N,01156.580,E,0.0,,241226,,,A");
const auto kRmcNoFix = Sentence("GNRMC,123519.00,V,,,,,,,241226,,,N");
const auto kGga = Sentence("GNGGA,123520.00,5742.000,N,01156.580,E,1,08,1.0,48.3,M,24.6,M,,");

// Logs the order of the power up and down
class FakeUart final : public hal::WithPowerControl<hal::IUart>
{
public:
    explicit FakeUart(std::vector<std::string>& log)
        : m_log(log)
    {
    }

    void Write(std::span<const uint8_t> data) final
    {
        written.emplace_back(data.begin(), data.end());
    }

    std::span<uint8_t> Read(std::span<uint8_t> data, milliseconds timeout) final
    {
        // Would block the job pool
        CHECK(timeout == 0ms);

        const auto count = std::min(data.size(), rx.size());
        std::copy_n(rx.begin(), count, data.begin());
        rx.erase(rx.begin(), rx.begin() + count);

        return data.first(count);
    }

    ListenerCookie AttachRxListener(IEventNotifier& new_notifier) final
    {
        notifier = &new_notifier;

        return ListenerCookie([this]() { notifier = nullptr; });
    }

    void Suspend() final
    {
        m_log.push_back("uart off");
    }

    void Resume() final
    {
        m_log.push_back("uart on");
    }

    std::deque<uint8_t> rx;
    std::vector<std::vector<uint8_t>> written;
    IEventNotifier* notifier {nullptr};

private:
    std::vector<std::string>& m_log;
};

class FakePower final : public hal::IGpio
{
public:
    explicit FakePower(std::vector<std::string>& log)
        : m_log(log)
    {
    }

    bool GetState() const final
    {
        return false;
    }

    void SetState(bool state) final
    {
        m_log.push_back(state ? "power on" : "power off");
    }

    ListenerCookie AttachIrqListener(std::function<void(bool)>) final
    {
        return {};
    }

private:
    std::vector<std::string>& m_log;
};

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        job_pool.AttachPooledThread(std::make_unique<GpsReader>(uart, power, state));
        SetThread(&job_pool);
        job_pool.Start("job_pool");
        RunLoopWhileReady();
    }

    void Enable(bool enabled)
    {
        state.Set<AS::gps::enabled>(enabled);
        RunLoopWhileReady();
    }

    // Disable it, and wait until it's powered off
    void PowerOff()
    {
        Enable(false);
        AdvanceTimeAndRunLoop(GpsReader::kLingerTime);
    }

    void Receive(std::string_view data)
    {
        REQUIRE(uart.notifier);
        uart.rx.insert(uart.rx.end(), data.begin(), data.end());
        uart.notifier->NotifyFromIsr();
        RunLoopWhileReady();
    }

    GpsStatus Status()
    {
        return state.Get<AS::gps::status>();
    }

    GpsData Position()
    {
        return *state.Get<AS::gps::position>();
    }

    static std::vector<uint8_t> Hint(std::optional<GpsPosition> position,
                                     std::optional<uint32_t> clock)
    {
        if (clock)
        {
            *clock += GpsReader::kHintTimeOffset.count();
        }
        const auto message = casic::AidIni(
            position, GpsReader::kHintPositionAccuracy, clock, GpsReader::kHintTimeAccuracy);

        return {message.begin(), message.end()};
    }

    std::vector<std::string> log;
    FakeUart uart {log};
    FakePower power {log};
    ApplicationState state;
    JobPoolThread job_pool;
};

} // namespace

TEST_SUITE_BEGIN("gps_reader");

TEST_CASE_FIXTURE(Fixture, "the GPS is only powered while enabled")
{
    using Log = std::vector<std::string>;

    CHECK(log == Log {"power off"});
    CHECK(uart.notifier == nullptr);

    log.clear();
    Enable(true);
    CHECK(log == Log {"power on", "uart on"});
    CHECK(Status() == GpsStatus::kSilent);

    Receive(kRmc);
    CHECK(Status() == GpsStatus::kPositionValid);
    // Not powered again
    CHECK(log.size() == 2);

    log.clear();
    PowerOff();
    CHECK(log == Log {"uart off", "power off"});
    CHECK(uart.notifier == nullptr);
    CHECK(Status() == GpsStatus::kSilent);

    // The timeouts are stopped
    AdvanceTimeAndRunLoop(1min);
    CHECK(Status() == GpsStatus::kSilent);

    log.clear();
    Enable(true);
    CHECK(log == Log {"power on", "uart on"});
    Receive(kRmc);
    CHECK(Status() == GpsStatus::kPositionValid);
}

TEST_CASE_FIXTURE(Fixture, "the GPS can be turned off before it has sent anything")
{
    Enable(true);
    log.clear();
    Enable(false);

    CHECK(log == std::vector<std::string> {"uart off", "power off"});
    CHECK(Status() == GpsStatus::kSilent);
}

TEST_CASE_FIXTURE(Fixture, "the GPS is left on for a while when it's disabled")
{
    state.Set<AS::clock>(kUtc);
    Enable(true);
    Receive(kRmcNoFix);
    // The hint
    REQUIRE(uart.written.size() == 1);
    Receive(kRmc);
    log.clear();

    Enable(false);
    CHECK(Status() == GpsStatus::kSilent);

    WHEN("it's enabled again before the timeout")
    {
        for (auto t = 0s; t < GpsReader::kLingerTime - 1s; t += 1s)
        {
            AdvanceTimeAndRunLoop(1s);
            Receive(kRmc);
        }
        CHECK(Status() == GpsStatus::kSilent);
        Enable(true);

        THEN("there's a fix at once, without a restart")
        {
            CHECK(Status() == GpsStatus::kPositionValid);
            CHECK(uart.written.size() == 1);

            // The timeout is cancelled
            AdvanceTimeAndRunLoop(1s);
            Receive(kRmc);
            CHECK(Status() == GpsStatus::kPositionValid);
            CHECK(log.empty());
        }
    }

    WHEN("the fix is lost meanwhile")
    {
        AdvanceTimeAndRunLoop(GpsReader::kFixTimeout);
        Receive(kRmcNoFix);
        Enable(true);

        THEN("it's still searching when enabled, without a new hint")
        {
            CHECK(Status() == GpsStatus::kNoFix);
            CHECK(uart.written.size() == 1);
            CHECK(log.empty());
        }
    }

    WHEN("it isn't enabled again")
    {
        AdvanceTimeAndRunLoop(GpsReader::kLingerTime - 1s);
        CHECK(log.empty());
        AdvanceTimeAndRunLoop(1s);

        THEN("it's turned off")
        {
            CHECK(log == std::vector<std::string> {"uart off", "power off"});
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the position and time are provided")
{
    Enable(true);
    Receive(kRmc);

    CHECK(Status() == GpsStatus::kPositionValid);
    CHECK(state.Get<AS::gps::utc>() == kUtc);
    CHECK(Position().position.latitude == doctest::Approx(57.685f));
    CHECK(Position().position.longitude == doctest::Approx(11.943f));
    CHECK(Position().speed == doctest::Approx(5.8f));
    CHECK(Position().heading == doctest::Approx(84.4f));
    CHECK_FALSE(Position().altitude);
    CHECK_FALSE(Position().hdop);

    AND_WHEN("a sentence with only a position and altitude follows")
    {
        Receive(kGga);

        THEN("the speed and heading are kept")
        {
            CHECK(Position().position.latitude == doctest::Approx(57.7f));
            CHECK(Position().altitude == doctest::Approx(48.3f));
            CHECK(Position().hdop == doctest::Approx(1.0f));
            CHECK(Position().speed == doctest::Approx(5.8f));
            CHECK(Position().heading == doctest::Approx(84.4f));
        }

        AND_WHEN("the next one is without an altitude")
        {
            Receive(kRmc);

            THEN("the altitude is kept")
            {
                CHECK(Position().position.latitude == doctest::Approx(57.685f));
                CHECK(Position().altitude == doctest::Approx(48.3f));
                CHECK(Position().hdop == doctest::Approx(1.0f));
            }
        }
    }

    AND_WHEN("standing still, without a heading")
    {
        Receive(kRmcStandingStill);

        THEN("the heading is kept")
        {
            CHECK(state.Get<AS::gps::utc>() == kUtc + 1);
            CHECK(Position().speed == 0.0f);
            CHECK(Position().heading == doctest::Approx(84.4f));
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a sentence can arrive in pieces, after garbage")
{
    Enable(true);
    Receive("\xff\x01*$GN");
    // Complete at the \r
    for (auto c : std::string_view(kRmc).substr(0, kRmc.size() - 1))
    {
        CHECK(Status() == GpsStatus::kNoFix);
        Receive(std::string_view(&c, 1));
    }

    CHECK(Status() == GpsStatus::kPositionValid);
    CHECK(state.Get<AS::gps::utc>() == kUtc);
}

TEST_CASE_FIXTURE(Fixture, "the status follows what is received")
{
    Enable(true);
    Receive(kRmcNoFix);
    CHECK(Status() == GpsStatus::kNoFix);
    CHECK(state.Get<AS::gps::utc>() == 0);

    Receive(kRmc);
    CHECK(Status() == GpsStatus::kPositionValid);

    WHEN("the fix is lost")
    {
        for (auto t = 0s; t < GpsReader::kFixTimeout - 1s; t += 1s)
        {
            AdvanceTimeAndRunLoop(1s);
            Receive(kRmcNoFix);
        }
        CHECK(Status() == GpsStatus::kPositionValid);
        AdvanceTimeAndRunLoop(1s);

        THEN("there's no fix until the next position")
        {
            CHECK(Status() == GpsStatus::kNoFix);
            Receive(kRmc);
            CHECK(Status() == GpsStatus::kPositionValid);
        }
    }

    WHEN("nothing more is received")
    {
        AdvanceTimeAndRunLoop(GpsReader::kDataTimeout + 1s);

        THEN("it's silent")
        {
            CHECK(Status() == GpsStatus::kSilent);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "the GPS gets the time and last fix as hints")
{
    using Written = std::vector<std::vector<uint8_t>>;
    constexpr GpsPosition kLastFix {.latitude = 57.685f, .longitude = 11.943f};

    Enable(true);
    Receive(kRmcNoFix);
    // Neither is known
    CHECK(uart.written.empty());
    PowerOff();

    WHEN("the time is known")
    {
        state.Set<AS::clock>(kUtc);
        Enable(true);

        THEN("it's sent when the GPS has started")
        {
            CHECK(uart.written.empty());
            Receive(kRmcNoFix);
            CHECK(uart.written == Written {Hint(std::nullopt, kUtc)});

            // Only once
            Receive(kRmcNoFix);
            CHECK(uart.written.size() == 1);
        }

        AND_WHEN("the GPS restarts after going silent")
        {
            Receive(kRmcNoFix);
            AdvanceTimeAndRunLoop(GpsReader::kDataTimeout + 1s);
            REQUIRE(Status() == GpsStatus::kSilent);
            Receive(kRmcNoFix);

            THEN("it's sent again")
            {
                CHECK(uart.written.size() == 2);
            }
        }

        AND_WHEN("the first data has a fix")
        {
            Receive(kRmc);

            THEN("nothing is sent")
            {
                CHECK(uart.written.empty());
            }
        }
    }

    WHEN("there was a fix when the GPS was turned off")
    {
        Enable(true);
        Receive(kRmc);
        Receive(kRmcNoFix);
        PowerOff();

        THEN("it's saved")
        {
            const auto last_fix = *state.Get<AS::gps::last_fix>();
            REQUIRE(last_fix);
            CHECK(last_fix->latitude == doctest::Approx(57.685f));
            CHECK(last_fix->longitude == doctest::Approx(11.943f));
        }

        AND_THEN("it's sent on the next start")
        {
            uart.written.clear();
            state.Set<AS::clock>(kUtc);
            Enable(true);
            Receive(kRmcNoFix);
            CHECK(uart.written == Written {Hint(kLastFix, kUtc)});
        }
    }

    WHEN("there was no fix when the GPS was turned off")
    {
        constexpr GpsPosition kEarlierFix {.latitude = 1, .longitude = 2};

        state.Set<AS::gps::last_fix>(kEarlierFix);
        Enable(true);
        Receive(kRmcNoFix);
        PowerOff();

        THEN("the earlier fix is kept")
        {
            CHECK(*state.Get<AS::gps::last_fix>() == kEarlierFix);
        }
    }
}

TEST_SUITE_END();
