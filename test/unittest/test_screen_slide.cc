#include "i_display_properties.hh"
#include "screen_slide.hh"
#include "test.hh"

#include <algorithm>
#include <functional>
#include <vector>

namespace
{

using Direction = ScreenSlide::Direction;

constexpr uint16_t kHeight = hal::GetDisplayExtents().height;
constexpr uint32_t kFull = ScreenSlide::kFullDurationMs;

// Each ms until it's done, including the last
std::vector<int>
GetOffsets(const ScreenSlide& slide, uint32_t start_time_ms)
{
    std::vector<int> out;

    for (auto i = 0U; i <= kFull; i++)
    {
        out.push_back(slide.GetOffset(start_time_ms + i));
        if (slide.IsDone(start_time_ms + i))
        {
            return out;
        }
    }

    FAIL("Never done");
    return out;
}

} // namespace

TEST_SUITE_BEGIN("screen_slide");

TEST_CASE("a slide goes from where it was released to the top or bottom")
{
    // The time wraps around during the last
    for (uint32_t start : {0U, 1000U, UINT32_MAX - 20})
    {
        for (auto from = 0; from <= kHeight; from++)
        {
            CAPTURE(start);
            CAPTURE(from);

            const auto up = GetOffsets(ScreenSlide(Direction::kUp, from, start), start);
            CHECK(up.front() == from);
            CHECK(up.back() == 0);
            CHECK(std::ranges::is_sorted(up, std::greater {}));

            const auto down = GetOffsets(ScreenSlide(Direction::kDown, from, start), start);
            CHECK(down.front() == from);
            CHECK(down.back() == kHeight);
            CHECK(std::ranges::is_sorted(down));
        }
    }
}

TEST_CASE("a slide accelerates down, and decelerates up")
{
    const ScreenSlide down(Direction::kDown, 0, 0);
    const ScreenSlide up(Direction::kUp, kHeight, 0);

    // A quarter of the distance in half the time
    CHECK(down.GetOffset(kFull / 2) == kHeight / 4);
    CHECK(up.GetOffset(kFull / 2) == kHeight / 4);
}

TEST_CASE("the duration depends on the distance")
{
    CHECK(GetOffsets(ScreenSlide(Direction::kUp, kHeight, 0), 0).size() == kFull + 1);
    CHECK(GetOffsets(ScreenSlide(Direction::kUp, kHeight / 4, 0), 0).size() == kFull / 2 + 1);

    // Already there
    CHECK(ScreenSlide(Direction::kUp, 0, 0).IsDone(0));
    CHECK(ScreenSlide(Direction::kDown, kHeight, 0).IsDone(0));
}

TEST_CASE("a finished slide stays where it is")
{
    CHECK(ScreenSlide(Direction::kUp, 100, 0).GetOffset(kFull * 10) == 0);
    CHECK(ScreenSlide(Direction::kDown, 100, 0).GetOffset(kFull * 10) == kHeight);
}

TEST_SUITE_END();
