#include "test.hh"
#include "track_bitmap.hh"

#include <cmath>
#include <numbers>

namespace
{

constexpr auto kWidth = TrackBitmap::kWidth;
constexpr auto kHeight = TrackBitmap::kHeight;
constexpr auto kScale = TrackBitmap::kMetersPerPixel;

using Pixel = TrackBitmap::Pixel;

int
CountPixels(const TrackBitmap& track)
{
    auto count = 0;

    for (auto y = 0; y < kHeight; y++)
    {
        for (auto x = 0; x < kWidth; x++)
        {
            count += track.IsSet(x, y);
        }
    }

    return count;
}

struct Extents
{
    int left {kWidth};
    int right {-1};
    int top {kHeight};
    int bottom {-1};

    int Width() const
    {
        return right - left + 1;
    }

    int Height() const
    {
        return bottom - top + 1;
    }
};

Extents
GetExtents(const TrackBitmap& track)
{
    Extents out;

    for (auto y = 0; y < kHeight; y++)
    {
        for (auto x = 0; x < kWidth; x++)
        {
            if (track.IsSet(x, y))
            {
                out.left = std::min(out.left, x);
                out.right = std::max(out.right, x);
                out.top = std::min(out.top, y);
                out.bottom = std::max(out.bottom, y);
            }
        }
    }

    return out;
}

// The set pixels around (and including) each set one
int
CountNeighbours(const TrackBitmap& track, int x, int y)
{
    auto count = 0;

    for (auto ny = std::max(y - 1, 0); ny <= std::min(y + 1, kHeight - 1); ny++)
    {
        for (auto nx = std::max(x - 1, 0); nx <= std::min(x + 1, kWidth - 1); nx++)
        {
            count += track.IsSet(nx, ny);
        }
    }

    return count;
}

} // namespace

TEST_SUITE_BEGIN("track_bitmap");

TEST_CASE("a new track is empty, and starts in the middle")
{
    TrackBitmap track;

    CHECK(CountPixels(track) == 0);
    CHECK(track.Current() == std::nullopt);

    track.MoveTo({0, 0});
    CHECK(CountPixels(track) == 1);
    CHECK(track.Current() == Pixel {kWidth / 2, kHeight / 2});
    CHECK(track.IsSet(kWidth / 2, kHeight / 2));
}

TEST_CASE("a track can start with a line, and far from the reference point")
{
    TrackBitmap track;

    track.LineTo({5000, -7000});
    CHECK(CountPixels(track) == 1);
    REQUIRE(track.Current());
    CHECK(std::abs(track.Current()->x - kWidth / 2) <= 1);
    CHECK(std::abs(track.Current()->y - kHeight / 2) <= 1);

    // Not zoomed out by that
    track.LineTo({5000 + 10 * kScale, -7000});
    CHECK(CountPixels(track) == 11);
}

TEST_CASE("lines are drawn with north up")
{
    TrackBitmap track;
    constexpr auto kX = kWidth / 2;
    constexpr auto kY = kHeight / 2;

    track.MoveTo({0, 0});
    track.LineTo({10 * kScale, 0});
    CHECK(track.Current() == Pixel {kX + 10, kY});
    track.LineTo({10 * kScale, 5 * kScale});
    CHECK(track.Current() == Pixel {kX + 10, kY - 5});
    track.LineTo({0, 0});
    CHECK(track.Current() == Pixel {kX, kY});

    for (auto x = 0; x <= 10; x++)
    {
        CHECK(track.IsSet(kX + x, kY));
    }
    for (auto y = 0; y <= 5; y++)
    {
        CHECK(track.IsSet(kX + 10, kY - y));
    }
    // The diagonal, in the middle
    CHECK((track.IsSet(kX + 5, kY - 2) || track.IsSet(kX + 5, kY - 3)));

    WHEN("it's continued elsewhere")
    {
        const auto before = CountPixels(track);
        track.MoveTo({-20 * kScale, -20 * kScale});
        track.LineTo({-22 * kScale, -20 * kScale});

        THEN("there's no line to there")
        {
            CHECK(CountPixels(track) == before + 3);
            CHECK(track.Current() == Pixel {kX - 22, kY + 20});
        }
    }
}

TEST_CASE("the picture is moved while the track fits in it")
{
    TrackBitmap track;

    // Right to the edge, and then over it
    track.MoveTo({0, 0});
    track.LineTo({(kWidth / 2 - 1) * kScale, 0});
    REQUIRE(track.Current()->x == kWidth - 1);
    const auto before = CountPixels(track);
    track.LineTo({(kWidth / 2) * kScale, 0});

    THEN("the track is centered, with the same scale")
    {
        const auto extents = GetExtents(track);

        CHECK(CountPixels(track) == before + 1);
        CHECK(extents.Width() == before + 1);
        CHECK(extents.Height() == 1);
        CHECK(std::abs(extents.left - (kWidth - 1 - extents.right)) <= 1);
        CHECK(track.Current()->x == extents.right);
    }

    THEN("it can be moved in all directions")
    {
        // Up and left
        track.LineTo({0, (kHeight / 2 + 4) * kScale});
        CHECK(track.Current()->y == GetExtents(track).top);
        CHECK(GetExtents(track).Height() == kHeight / 2 + 5);
        // Down again
        track.LineTo({0, 0});
        track.LineTo({0, -20 * kScale});
        CHECK(track.Current()->y == GetExtents(track).bottom);
        CHECK(GetExtents(track).Height() == kHeight / 2 + 25);
        CHECK(GetExtents(track).Width() == before + 1);
    }
}

TEST_CASE("the picture is zoomed out when the track doesn't fit")
{
    TrackBitmap track;

    track.MoveTo({0, 0});
    track.LineTo({(kWidth - 1) * kScale, 0});
    REQUIRE(GetExtents(track).Width() == kWidth);

    track.LineTo({kWidth * kScale, 0});

    THEN("the track is half as big")
    {
        const auto extents = GetExtents(track);

        CHECK(extents.Width() == kWidth / 2 + 1);
        CHECK(extents.Height() == 1);
        CHECK(track.Current()->x == extents.right);
    }

    THEN("new lines have the new scale")
    {
        const auto x = track.Current()->x;

        track.LineTo({(kWidth + 10) * kScale, 0});
        CHECK(track.Current()->x == x + 5);
    }
}

TEST_CASE("a long jump zooms out as much as needed")
{
    TrackBitmap track;

    track.MoveTo({0, 0});
    // To the south-west, i.e., to pixels far outside
    track.LineTo({-10000, -10000});

    const auto extents = GetExtents(track);
    // The highest zoom level where it fits
    CHECK(extents.Height() > kHeight / 2);
    CHECK(std::abs(extents.Width() - extents.Height()) <= 1);
    CHECK(track.Current() == Pixel {extents.left, extents.bottom});
    CHECK(track.IsSet(extents.right, extents.top));
}

TEST_CASE("a growing track stays connected, in its shape")
{
    constexpr auto kTurns = 6.0f;

    TrackBitmap track;
    track.MoveTo({0, 0});

    // An ellipse-shaped spiral, up to about 6 x 3 km. The last turn is the outermost
    for (auto angle = 0.0f; angle < kTurns * 2 * std::numbers::pi_v<float>; angle += 0.01f)
    {
        const auto radius = 80 * angle;
        track.LineTo({radius * std::cos(angle), radius / 2 * std::sin(angle)});

        const auto current = track.Current();
        REQUIRE(current);
        REQUIRE(track.IsSet(current->x, current->y));
    }

    const auto extents = GetExtents(track);
    // Uses at least about half of the picture
    CHECK(extents.Width() >= kWidth / 2);
    CHECK(static_cast<float>(extents.Width()) / extents.Height() ==
          doctest::Approx(2).epsilon(0.1));

    auto alone = 0;
    for (auto y = 0; y < kHeight; y++)
    {
        for (auto x = 0; x < kWidth; x++)
        {
            // The ends have one neighbour, and the others two
            alone += track.IsSet(x, y) && CountNeighbours(track, x, y) < 2;
        }
    }
    CHECK(alone == 0);
}

TEST_CASE("the generation is changed with the picture")
{
    TrackBitmap track;
    auto generation = track.Generation();
    const auto changed = [&]() {
        const auto previous = std::exchange(generation, track.Generation());

        return generation != previous;
    };

    track.MoveTo({0, 0});
    CHECK(changed());
    track.LineTo({10 * kScale, 0});
    CHECK(changed());

    // Within the same pixel
    track.LineTo({10.4f * kScale, -0.4f * kScale});
    track.MoveTo({10.2f * kScale, 0});
    CHECK_FALSE(changed());

    // Over the same pixels, but to another position
    track.LineTo({0, 0});
    CHECK(changed());

    track.LineTo({1000, 0});
    CHECK(changed());

    // Doesn't go back to an earlier value
    track.Clear();
    CHECK(changed());
    CHECK(CountPixels(track) == 0);
    CHECK(track.Current() == std::nullopt);
    track.MoveTo({0, 0});
    CHECK(changed());

    // In the original scale again
    track.LineTo({10 * kScale, 0});
    CHECK(CountPixels(track) == 11);
}

TEST_SUITE_END();
