#include "application_validator.hh"
#include "job_pool_thread.hh"
#include "mock_event_notifier.hh"
#include "test.hh"
#include "thread_fixture.hh"

namespace
{

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        job_pool.AttachPooledThread(std::make_unique<ApplicationValidator>(state, post_office));
        SetThread(&job_pool);

        job_pool.Start("job_pool");
        RunLoopWhileReady();
    }

    void SetConnected(bool connected)
    {
        state.Set<AS::bluetooth::connected>(connected);
        RunLoopWhileReady();
    }

    unsigned ValidCount()
    {
        mailbox->Collect().On<MSG::application_is_valid>([this]() { m_valid_count++; });

        return m_valid_count;
    }

    ApplicationState state;
    PostOffice<MSG::AllMessages> post_office;
    NullEventNotifier notifier;
    std::unique_ptr<Mailbox<MSG::AllMessages>> mailbox {
        post_office.Subscribe<MSG::application_is_valid>(notifier)};

    JobPoolThread job_pool;

private:
    unsigned m_valid_count {0};
};

} // namespace

TEST_SUITE_BEGIN("application_validator");

TEST_CASE_FIXTURE(Fixture, "the application is valid when connected, after the grace period")
{
    GIVEN("a connection during the grace period")
    {
        SetConnected(true);
        AdvanceTimeAndRunLoop(ApplicationValidator::kValidAfter - 1ms);
        CHECK(ValidCount() == 0);

        WHEN("the grace period has passed")
        {
            AdvanceTimeAndRunLoop(1ms);

            THEN("it's reported once, with nothing more to wake up for")
            {
                CHECK(ValidCount() == 1);
                AdvanceTimeAndRunLoop(1h);
                CHECK(ValidCount() == 1);
                CHECK(NextWakeupTime() == std::nullopt);
            }

            AND_WHEN("it's reconnected")
            {
                SetConnected(false);
                SetConnected(true);

                THEN("it's not reported again")
                {
                    CHECK(ValidCount() == 1);
                }
            }
        }

        WHEN("the connection is lost before the grace period has passed")
        {
            SetConnected(false);
            CHECK(ValidCount() == 0);
            AdvanceTimeAndRunLoop(1ms);

            THEN("it's still reported, since it has been connected")
            {
                CHECK(ValidCount() == 1);
            }
        }
    }

    GIVEN("no connection during the grace period")
    {
        AdvanceTimeAndRunLoop(ApplicationValidator::kValidAfter);

        THEN("it's not reported, regardless of the time")
        {
            CHECK(ValidCount() == 0);
            AdvanceTimeAndRunLoop(1h);
            CHECK(ValidCount() == 0);
        }

        WHEN("it's connected")
        {
            SetConnected(true);

            THEN("it's reported directly")
            {
                CHECK(ValidCount() == 1);
            }
        }
    }
}

TEST_SUITE_END();
