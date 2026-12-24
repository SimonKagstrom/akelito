#include "hal/mock/mock_nvm.hh"
#include "job_pool_thread.hh"
#include "storage.hh"
#include "test.hh"
#include "thread_fixture.hh"

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

using Conf = AS::configuration;
// A string parameter, from the libmaelir unittest parameters
using Text = AS::test_persistent::text;
// An optional struct
using LastFix = AS::gps::last_fix;

constexpr GpsPosition kFix {.latitude = 57.7f, .longitude = 11.9f};

namespace
{

using Blob = std::vector<uint8_t>;

template <typename T>
Blob
ToBlob(const T& value)
{
    Blob out(sizeof(value));
    std::memcpy(out.data(), &value, sizeof(value));

    return out;
}

class Fixture : public ThreadFixture
{
public:
    Fixture()
    {
        nvm_calls.push_back(NAMED_ALLOW_CALL(nvm, GetBlob(_, _)).LR_RETURN(GetBlob(_1, _2)));
        nvm_calls.push_back(NAMED_ALLOW_CALL(nvm, SetBlob(_, _)).LR_SIDE_EFFECT({
            blobs[_1] = Blob(_2.begin(), _2.end());
            writes++;
        }));
        nvm_calls.push_back(NAMED_ALLOW_CALL(nvm, EraseKey(_)).LR_SIDE_EFFECT({
            blobs.erase(_1);
            writes++;
        }));
        nvm_calls.push_back(NAMED_ALLOW_CALL(nvm, Commit()).LR_SIDE_EFFECT(commits++));
    }

    /// Store a value in the NVM, as INvm does (4 bytes)
    void StoreValue(uint32_t key, uint32_t value)
    {
        blobs[key] = ToBlob(value);
    }

    /// Store a string in the NVM, as INvm does (with the NUL)
    void StoreString(uint32_t key, std::string_view value)
    {
        blobs[key] = Blob(value.begin(), value.end());
        blobs[key].push_back('\0');
    }

    std::optional<uint32_t> StoredValue(uint32_t key) const
    {
        if (auto it = blobs.find(key); it != blobs.end() && it->second.size() == sizeof(uint32_t))
        {
            uint32_t value;
            std::memcpy(&value, it->second.data(), sizeof(value));

            return value;
        }

        return std::nullopt;
    }

    std::optional<size_t> GetBlob(uint32_t key, std::span<uint8_t> data) const
    {
        auto it = blobs.find(key);
        if (it == blobs.end())
        {
            return std::nullopt;
        }
        if (it->second.size() <= data.size())
        {
            std::ranges::copy(it->second, data.begin());
        }

        return it->second.size();
    }

    /// Start the storage, which loads what's in blobs
    void Start()
    {
        job_pool.AttachPooledThread(std::make_unique<Storage>(state, nvm));
        SetThread(&job_pool);

        job_pool.Start("job_pool");
        RunLoopWhileReady();
    }

    // The NVM contents
    std::map<uint32_t, Blob> blobs;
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
    StoreValue(Conf::navigation_buzz::kNameHash, 0);
    StoreValue(Conf::brightness_mode::kNameHash, std::to_underlying(BrightnessMode::kMedium));
    StoreString(Text::kNameHash, "stored");
    blobs[LastFix::kNameHash] = ToBlob(kFix);

    // Before the thread is started, so the others see them from the start
    Storage storage(state, nvm);

    CHECK(state.Get<Conf::navigation_buzz>() == false);
    CHECK(state.Get<Conf::brightness_mode>() == BrightnessMode::kMedium);
    CHECK(*state.Get<Text>() == "stored");
    CHECK(*state.Get<LastFix>() == kFix);
}

TEST_CASE_FIXTURE(Fixture, "invalid stored values keep the defaults")
{
    // E.g., a corrupt NVM
    StoreValue(Conf::navigation_buzz::kNameHash, 2);
    StoreValue(Conf::brightness_mode::kNameHash, std::to_underlying(BrightnessMode::kValueCount));
    // E.g., the struct has changed since
    blobs[LastFix::kNameHash] = Blob(sizeof(GpsPosition) + 1);

    Start();

    CHECK(state.Get<Conf::navigation_buzz>() == true);
    CHECK(state.Get<Conf::brightness_mode>() == BrightnessMode::kAuto);
    CHECK(*state.Get<LastFix>() == std::nullopt);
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
            CHECK(StoredValue(Conf::navigation_buzz::kNameHash) == 0);
            CHECK_FALSE(blobs.contains(Conf::brightness_mode::kNameHash));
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
            CHECK(StoredValue(Conf::navigation_buzz::kNameHash) == 0);
            CHECK(blobs.at(Text::kNameHash) == Blob {'c', 'h', 'a', 'n', 'g', 'e', 'd', '\0'});
            CHECK(commits == 1);
        }
    }

    WHEN("an optional struct is set")
    {
        state.Set<LastFix>(kFix);
        RunLoopWhileReady();

        THEN("its value is stored")
        {
            CHECK(blobs.at(LastFix::kNameHash) == ToBlob(kFix));
            CHECK(commits == 1);
        }

        AND_WHEN("it's cleared")
        {
            state.Set<LastFix>(std::nullopt);
            RunLoopWhileReady();

            THEN("it's erased")
            {
                CHECK_FALSE(blobs.contains(LastFix::kNameHash));
                CHECK(commits == 2);
            }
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
