#include "demo_app.hh"
#include "job_pool_thread.hh"
#include "position_offset.hh"
#include "test.hh"
#include "thread_fixture.hh"

namespace
{

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        job_pool.AttachPooledThread(std::make_unique<DemoApp>(state, post_office));
        SetThread(&job_pool);
        job_pool.Start("job_pool");
        state.Set<AS::demo_mode>(true);
        RunLoopWhileReady();
    }

    ApplicationState state;
    PostOffice<MSG::AllMessages> post_office;
    JobPoolThread job_pool;
};

} // namespace

TEST_SUITE_BEGIN("demo_app");

TEST_CASE_FIXTURE(Fixture, "the demo GPS moves while it's enabled")
{
    AdvanceTimeAndRunLoop(1min);
    CHECK(state.Get<AS::gps::status>() == GpsStatus::kSilent);

    state.Set<AS::gps::enabled>(true);
    RunLoopWhileReady();
    CHECK(state.Get<AS::gps::status>() == GpsStatus::kNoFix);

    AdvanceTimeAndRunLoop(DemoApp::kGpsFixTime);
    REQUIRE(state.Get<AS::gps::status>() == GpsStatus::kPositionValid);

    // More than a full lap
    auto distance = 0.0f;
    for (auto i = 0; i < 2500; i++)
    {
        const auto before = state.Get<AS::gps::position>()->position;
        const auto utc = state.Get<AS::gps::utc>();
        AdvanceTimeAndRunLoop(1s);

        const auto moved = MetersBetween(before, state.Get<AS::gps::position>()->position);
        // Shorter around corners, and with some rounding
        REQUIRE(moved < DemoApp::kMaximumSpeed + 0.7f);
        REQUIRE(state.Get<AS::gps::utc>() == utc + 1);
        distance += moved;
    }
    CHECK(distance > 2500 * DemoApp::kMinimumSpeed * 0.95f);
    CHECK(distance < 2500 * DemoApp::kMaximumSpeed * 1.05f);

    // The fast clock is stopped, to not disturb the time from the GPS
    const auto clock = state.Get<AS::clock>();
    AdvanceTimeAndRunLoop(5s);
    CHECK(state.Get<AS::clock>() == clock);

    state.Set<AS::gps::enabled>(false);
    AdvanceTimeAndRunLoop(1s);
    CHECK(state.Get<AS::gps::status>() == GpsStatus::kSilent);
    CHECK(state.Get<AS::clock>() > clock);

    const auto position = *state.Get<AS::gps::position>();
    AdvanceTimeAndRunLoop(5s);
    CHECK(*state.Get<AS::gps::position>() == position);
}

TEST_SUITE_END();
