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
        job_pool.AttachPooledThread(std::make_unique<ApplicationValidator>(post_office));
        SetThread(&job_pool);

        job_pool.Start("job_pool");
        RunLoopWhileReady();
    }

    unsigned ValidCount()
    {
        mailbox->Collect().On<MSG::application_is_valid>([this]() { m_valid_count++; });

        return m_valid_count;
    }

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

TEST_CASE_FIXTURE(Fixture, "the application is valid once it has run for a while")
{
    AdvanceTimeAndRunLoop(ApplicationValidator::kValidAfter - 1ms);
    CHECK(ValidCount() == 0);

    WHEN("the time has passed")
    {
        AdvanceTimeAndRunLoop(1ms);

        THEN("it's reported once, with nothing more to wake up for")
        {
            CHECK(ValidCount() == 1);
            AdvanceTimeAndRunLoop(1h);
            CHECK(ValidCount() == 1);
            CHECK(NextWakeupTime() == std::nullopt);
        }
    }
}

TEST_SUITE_END();
