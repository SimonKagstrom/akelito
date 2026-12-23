#include "hal/mock/mock_nvm.hh"
#include "job_pool_thread.hh"
#include "storage.hh"
#include "test.hh"
#include "thread_fixture.hh"

#include <map>
#include <memory>
#include <string>
#include <vector>

using Conf = AS::configuration;
// A string parameter, from the libmaelir unittest parameters
using Text = AS::test_persistent::text;

namespace
{

template <typename T>
std::optional<T>
Lookup(const std::map<uint32_t, T>& map, uint32_t key)
{
    if (auto it = map.find(key); it != map.end())
    {
        return it->second;
    }

    return std::nullopt;
}

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        nvm_calls.push_back(NAMED_ALLOW_CALL(nvm, GetUint32_t(_)).LR_RETURN(Lookup(values, _1)));
        nvm_calls.push_back(NAMED_ALLOW_CALL(nvm, GetString(_)).LR_RETURN(Lookup(strings, _1)));
        nvm_calls.push_back(NAMED_ALLOW_CALL(nvm, SetUint32_t(_, _)).LR_SIDE_EFFECT({
            values[_1] = _2;
            writes++;
        }));
        nvm_calls.push_back(NAMED_ALLOW_CALL(nvm, SetString(_, _)).LR_SIDE_EFFECT({
            strings[_1] = std::string(_2);
            writes++;
        }));
        nvm_calls.push_back(NAMED_ALLOW_CALL(nvm, Commit()).LR_SIDE_EFFECT(commits++));
    }

    /// Start the storage, which loads what's in values/strings
    void Start()
    {
        job_pool.AttachPooledThread(std::make_unique<Storage>(state, nvm));
        SetThread(&job_pool);

        job_pool.Start("job_pool");
        RunLoopWhileReady();
    }

    // The NVM contents
    std::map<uint32_t, uint32_t> values;
    std::map<uint32_t, std::string> strings;
    unsigned writes {0};
    unsigned commits {0};

    MockNvm nvm;
    std::vector<std::unique_ptr<trompeloeil::expectation>> nvm_calls;

    ApplicationState state;

    // Last, since it owns the storage
    JobPoolThread job_pool;
};

} // namespace

TEST_SUITE_BEGIN("storage");

TEST_CASE_FIXTURE(Fixture, "the defaults are kept when nothing is stored")
{
    Start();

    CHECK(state.Get<Conf::navigation_buzz>() == true);
    CHECK(state.Get<Conf::brightness_mode>() == BrightnessMode::kAuto);
    CHECK(*state.Get<Text>() == "");

    AND_THEN("nothing is written")
    {
        CHECK(writes == 0);
        CHECK(commits == 0);
    }
}

TEST_CASE_FIXTURE(Fixture, "stored values are loaded on construction")
{
    values[Conf::navigation_buzz::kNameHash] = 0;
    values[Conf::brightness_mode::kNameHash] = std::to_underlying(BrightnessMode::kMedium);
    strings[Text::kNameHash] = "stored";

    // Before the thread is started, so the others see them from the start
    Storage storage(state, nvm);

    CHECK(state.Get<Conf::navigation_buzz>() == false);
    CHECK(state.Get<Conf::brightness_mode>() == BrightnessMode::kMedium);
    CHECK(*state.Get<Text>() == "stored");
}

TEST_CASE_FIXTURE(Fixture, "invalid stored values keep the defaults")
{
    // E.g., a corrupt NVM
    values[Conf::navigation_buzz::kNameHash] = 2;
    values[Conf::brightness_mode::kNameHash] = std::to_underlying(BrightnessMode::kValueCount);

    Start();

    CHECK(state.Get<Conf::navigation_buzz>() == true);
    CHECK(state.Get<Conf::brightness_mode>() == BrightnessMode::kAuto);
    CHECK(writes == 0);
}

TEST_CASE_FIXTURE(Fixture, "changes are stored")
{
    Start();

    WHEN("a value is changed")
    {
        state.Set<Conf::navigation_buzz>(false);
        RunLoopWhileReady();

        THEN("only it is stored, and committed")
        {
            CHECK(writes == 1);
            CHECK(values.at(Conf::navigation_buzz::kNameHash) == 0);
            CHECK_FALSE(values.contains(Conf::brightness_mode::kNameHash));
            CHECK(commits == 1);
        }

        AND_WHEN("the storage is started again, e.g., after a reboot")
        {
            ApplicationState next_state;
            Storage next_storage(next_state, nvm);

            THEN("the stored value is loaded")
            {
                CHECK(next_state.Get<Conf::navigation_buzz>() == false);
            }
        }
    }

    WHEN("values are written together")
    {
        {
            auto qw = state.CheckoutQueuedWriter<Conf::navigation_buzz, Text>();

            qw.Set<Conf::navigation_buzz>(false);
            qw.Set<Text>("changed");
        }
        RunLoopWhileReady();

        THEN("they are stored together, with a single commit")
        {
            CHECK(writes == 2);
            CHECK(values.at(Conf::navigation_buzz::kNameHash) == 0);
            CHECK(strings.at(Text::kNameHash) == "changed");
            CHECK(commits == 1);
        }
    }

    WHEN("a value is changed, and changed back before it's seen")
    {
        state.Set<Conf::navigation_buzz>(false);
        state.Set<Conf::navigation_buzz>(true);
        RunLoopWhileReady();

        THEN("nothing is stored")
        {
            CHECK(writes == 0);
            CHECK(commits == 0);
        }
    }

    WHEN("a parameter which isn't persistent is changed")
    {
        state.Set<AS::steps>(100);
        RunLoopWhileReady();

        THEN("nothing is stored")
        {
            CHECK(writes == 0);
        }
    }
}

TEST_SUITE_END();
