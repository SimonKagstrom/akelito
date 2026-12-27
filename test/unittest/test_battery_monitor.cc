#include "battery_monitor.hh"
#include "job_pool_thread.hh"
#include "test.hh"
#include "thread_fixture.hh"

namespace
{

// 2025-12-12 00:00 UTC
constexpr uint32_t kStartTime = 1765497600;

class FakeVoltmeter : public hal::IVoltmeter
{
public:
    std::optional<uint32_t> ReadMillivolts() final
    {
        return millivolts;
    }

    std::optional<uint32_t> millivolts {1900};
};

class FakeGpio : public hal::IGpio
{
public:
    bool GetState() const final
    {
        return state;
    }

    void SetState(bool new_state) final
    {
        state = new_state;
        on_change(state);
    }

    ListenerCookie AttachIrqListener(std::function<void(bool)> on_state_change) final
    {
        on_change = std::move(on_state_change);
        return ListenerCookie([this]() { on_change = [](bool) {}; });
    }

    std::function<void(bool)> on_change {[](bool) {}};
    bool state {false};
};

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        job_pool.AttachPooledThread(std::move(monitor_owner));
        SetThread(&job_pool);

        job_pool.Start("job_pool");
        RunLoopWhileReady();
    }

    // Measure at the battery, i.e., after the divider
    void Tick(uint32_t battery_mv)
    {
        voltmeter.millivolts = battery_mv / 2;
        m_clock += 60;
        state.Set<AS::clock>(m_clock);
        RunLoopWhileReady();
    }

    void SetCharging(bool charging)
    {
        charging_on.SetState(charging);
        RunLoopWhileReady();
    }

    void SetStandbyMode(bool standby_mode)
    {
        state.Set<AS::standby_mode>(standby_mode);
        RunLoopWhileReady();
    }

    uint16_t Millivolts()
    {
        return state.Get<AS::battery::millivolts>();
    }

    ApplicationState state;
    FakeVoltmeter voltmeter;
    FakeGpio charging_on;
    FakeGpio charging_done;

    std::unique_ptr<BatteryMonitor> monitor_owner {
        std::make_unique<BatteryMonitor>(voltmeter, 2, charging_on, charging_done, state)};

    JobPoolThread job_pool;

private:
    uint32_t m_clock {kStartTime};
};

} // namespace

TEST_SUITE_BEGIN("battery_monitor");

TEST_CASE_FIXTURE(Fixture, "the first measurement is used directly")
{
    CHECK(Millivolts() == 3800);
    CHECK(state.Get<AS::battery::soc>() == 40);
}

TEST_CASE_FIXTURE(Fixture, "measurements are averaged once the window is full")
{
    // Startup measured 3800, so one short of a full window
    for (auto i = 0u; i < BatteryMonitor::kAverageSamples - 2; i++)
    {
        Tick(3900);
        CHECK(Millivolts() == 3800);
    }

    Tick(3900);
    CHECK(Millivolts() == 3880);

    // Old measurements fall out of the window
    for (auto i = 0u; i < BatteryMonitor::kAverageSamples; i++)
    {
        Tick(3700);
    }
    CHECK(Millivolts() == 3700);
    CHECK(state.Get<AS::battery::soc>() == BatteryMonitor::MillivoltsToSoc(3700));
}

TEST_CASE_FIXTURE(Fixture, "a single deviating measurement is damped")
{
    for (auto i = 0u; i < BatteryMonitor::kAverageSamples; i++)
    {
        Tick(3800);
    }

    Tick(3800 + 50 * BatteryMonitor::kAverageSamples);
    CHECK(Millivolts() == 3850);
}

TEST_CASE_FIXTURE(Fixture, "the average restarts when the charging state changes")
{
    for (auto i = 0u; i < BatteryMonitor::kAverageSamples; i++)
    {
        Tick(3800);
    }

    voltmeter.millivolts = 4100 / 2;
    SetCharging(true);
    CHECK(state.Get<AS::battery::charging>());
    CHECK(Millivolts() == 3800);

    for (auto i = 0u; i < BatteryMonitor::kAverageSamples - 1; i++)
    {
        Tick(4100);
    }
    CHECK(Millivolts() == 4100);

    voltmeter.millivolts = 3780 / 2;
    SetCharging(false);
    CHECK_FALSE(state.Get<AS::battery::charging>());
    CHECK(Millivolts() == 4100);

    for (auto i = 0u; i < BatteryMonitor::kAverageSamples - 1; i++)
    {
        Tick(3780);
    }
    CHECK(Millivolts() == 3780);
}

TEST_CASE_FIXTURE(Fixture, "measurements from the night are dropped")
{
    for (auto i = 0u; i < BatteryMonitor::kAverageSamples; i++)
    {
        Tick(3800);
    }

    // The clock is stopped in standby mode
    voltmeter.millivolts = 3700 / 2;
    SetStandbyMode(true);
    CHECK(Millivolts() == 3800);

    voltmeter.millivolts = 3600 / 2;
    SetStandbyMode(false);
    CHECK(Millivolts() == 3800);

    for (auto i = 0u; i < BatteryMonitor::kAverageSamples - 1; i++)
    {
        Tick(3600);
    }
    CHECK(Millivolts() == 3600);
}

TEST_CASE_FIXTURE(Fixture, "failed measurements are skipped")
{
    voltmeter.millivolts = std::nullopt;
    state.Set<AS::clock>(kStartTime);
    RunLoopWhileReady();

    CHECK(Millivolts() == 3800);
}
