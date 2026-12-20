#include "job_pool_thread.hh"
#include "mock_event_notifier.hh"
#include "navigation_handler.hh"
#include "test.hh"
#include "thread_fixture.hh"

#include <vector>

using Event = MSG::NavigationEvent;
using Events = std::vector<Event>;

namespace
{

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        // Pooled, like on the target. The job pool owns it from here on
        job_pool.AttachPooledThread(std::move(handler_owner));
        SetThread(&job_pool);

        job_pool.Start("job_pool");
        RunLoopWhileReady();
    }

    // Like Gadgetbridge: the next turn, and the distance to it
    void Navigate(TurnSymbol symbol, uint32_t distance)
    {
        state.Set<AS::navigation::turn_symbol>(symbol);
        state.Set<AS::navigation::distance_to_next>(distance);
        state.Set<AS::navigation::active>(true);
        RunLoopWhileReady();
    }

    void EndNavigation()
    {
        state.Set<AS::navigation::active>(false);
        RunLoopWhileReady();
    }

    // The events since the last call
    Events CollectEvents()
    {
        Events out;

        mailbox->Collect().On<MSG::navigation_event>(
            [&out](auto msg) { out.push_back(msg->event); });

        return out;
    }

    ApplicationState state;
    PostOffice<MSG::AllMessages> post_office;
    NullEventNotifier mailbox_notifier;
    std::unique_ptr<Mailbox<MSG::AllMessages>> mailbox {
        post_office.Subscribe<MSG::navigation_event>(mailbox_notifier)};

    std::unique_ptr<NavigationHandler> handler_owner {
        std::make_unique<NavigationHandler>(state, post_office)};
    // Valid after handler_owner has been moved to the job pool
    NavigationHandler& handler {*handler_owner};

    JobPoolThread job_pool;
};

constexpr auto kNear = NavigationHandler::kNearDistance;
constexpr auto kAt = NavigationHandler::kAtDistance;
constexpr auto kNewTurn = NavigationHandler::kNewTurnDistance;

} // namespace

TEST_SUITE_BEGIN("navigation_handler");

TEST_CASE_FIXTURE(Fixture, "nothing is sent without navigation")
{
    state.Set<AS::navigation::turn_symbol>(TurnSymbol::kTurnLeft);
    state.Set<AS::navigation::distance_to_next>(5);
    RunLoopWhileReady();

    CHECK(handler.CurrentState() == NavigationHandler::State::kNavigationOff);
    CHECK(CollectEvents().empty());
}

TEST_CASE_FIXTURE(Fixture, "approaching a turn gives far, near and at once each")
{
    Navigate(TurnSymbol::kTurnLeft, 200);
    CHECK(CollectEvents() == Events {Event::kFar});

    Navigate(TurnSymbol::kTurnLeft, kNear + 1);
    CHECK(CollectEvents().empty());

    Navigate(TurnSymbol::kTurnLeft, kNear);
    CHECK(CollectEvents() == Events {Event::kNear});

    Navigate(TurnSymbol::kTurnLeft, kAt + 1);
    CHECK(CollectEvents().empty());

    Navigate(TurnSymbol::kTurnLeft, kAt);
    CHECK(CollectEvents() == Events {Event::kAt});

    Navigate(TurnSymbol::kTurnLeft, 0);
    CHECK(CollectEvents().empty());
}

TEST_CASE_FIXTURE(Fixture, "starting close to a turn skips near")
{
    Navigate(TurnSymbol::kTurnRight, kAt);

    CHECK(CollectEvents() == Events {Event::kFar, Event::kAt});
}

TEST_CASE_FIXTURE(Fixture, "jitter doesn't repeat events")
{
    Navigate(TurnSymbol::kTurnLeft, kNear);
    REQUIRE(CollectEvents() == Events {Event::kFar, Event::kNear});

    WHEN("the distance jitters around the near distance")
    {
        Navigate(TurnSymbol::kTurnLeft, kNear + kNewTurn);
        Navigate(TurnSymbol::kTurnLeft, kNear);

        THEN("nothing is sent")
        {
            CHECK(CollectEvents().empty());
            CHECK(handler.CurrentState() == NavigationHandler::State::kNear);
        }
    }

    WHEN("the distance jitters around the at distance")
    {
        Navigate(TurnSymbol::kTurnLeft, kAt);
        REQUIRE(CollectEvents() == Events {Event::kAt});

        Navigate(TurnSymbol::kTurnLeft, kAt + kNewTurn);
        Navigate(TurnSymbol::kTurnLeft, kAt);

        THEN("nothing more is sent")
        {
            CHECK(CollectEvents().empty());
            CHECK(handler.CurrentState() == NavigationHandler::State::kAt);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a new turn starts over")
{
    Navigate(TurnSymbol::kTurnLeft, 5);
    REQUIRE(CollectEvents() == Events {Event::kFar, Event::kAt});

    WHEN("the symbol changes")
    {
        Navigate(TurnSymbol::kTurnRight, 100);

        THEN("it's far again")
        {
            CHECK(CollectEvents() == Events {Event::kFar});
        }

        AND_WHEN("approaching the new turn")
        {
            Navigate(TurnSymbol::kTurnRight, kNear);
            Navigate(TurnSymbol::kTurnRight, kAt);

            THEN("near and at are sent again")
            {
                CHECK(CollectEvents() == Events {Event::kFar, Event::kNear, Event::kAt});
            }
        }
    }

    WHEN("the next turn has the same symbol, just beyond the new turn distance")
    {
        Navigate(TurnSymbol::kTurnLeft, 5 + kNewTurn);
        REQUIRE(CollectEvents().empty());

        Navigate(TurnSymbol::kTurnLeft, 5 + kNewTurn + 1);

        THEN("it's a new turn, which is near")
        {
            CHECK(CollectEvents() == Events {Event::kFar, Event::kNear});
        }
    }

    WHEN("the next turn has the same symbol, further away")
    {
        Navigate(TurnSymbol::kTurnLeft, 100);

        THEN("it's far again")
        {
            CHECK(CollectEvents() == Events {Event::kFar});
        }

        AND_WHEN("approaching the new turn")
        {
            Navigate(TurnSymbol::kTurnLeft, kAt);

            THEN("at is sent again")
            {
                CHECK(CollectEvents() == Events {Event::kFar, Event::kAt});
            }
        }
    }

    WHEN("the next turn is close by")
    {
        Navigate(TurnSymbol::kTurnRight, 10);

        THEN("at is sent again directly")
        {
            CHECK(CollectEvents() == Events {Event::kFar, Event::kAt});
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "a new turn while near doesn't give at for the old turn")
{
    Navigate(TurnSymbol::kTurnLeft, kNear);
    REQUIRE(CollectEvents() == Events {Event::kFar, Event::kNear});

    // E.g., walked past before getting an update within the at distance
    Navigate(TurnSymbol::kStraight, 300);

    CHECK(CollectEvents() == Events {Event::kFar});
    CHECK(handler.CurrentState() == NavigationHandler::State::kFar);
}

TEST_CASE_FIXTURE(Fixture, "turns without a symbol are never close")
{
    // Off route
    Navigate(TurnSymbol::kNone, 5);

    CHECK(CollectEvents() == Events {Event::kFar});
    CHECK(handler.CurrentState() == NavigationHandler::State::kFar);
}

TEST_CASE_FIXTURE(Fixture, "navigation can end in any state")
{
    SUBCASE("far")
    {
        Navigate(TurnSymbol::kTurnLeft, 200);
    }
    SUBCASE("near")
    {
        Navigate(TurnSymbol::kTurnLeft, kNear);
    }
    SUBCASE("at")
    {
        Navigate(TurnSymbol::kTurnLeft, kAt);
    }
    CollectEvents();

    EndNavigation();

    CHECK(handler.CurrentState() == NavigationHandler::State::kNavigationOff);
    CHECK(CollectEvents().empty());

    AND_WHEN("navigation starts again")
    {
        Navigate(TurnSymbol::kTurnLeft, kAt);

        THEN("the turn is indicated again")
        {
            CHECK(CollectEvents() == Events {Event::kFar, Event::kAt});
        }
    }
}

TEST_SUITE_END();
