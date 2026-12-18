#include "i_display_properties.hh"
#include "rgb111_frame.hh"
#include "sliding_display.hh"
#include "test.hh"

#include <cstdlib>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace
{

constexpr auto kHeight = static_cast<int>(hal::kDisplayHeight);
constexpr auto kRowBytes = hal::kDisplayWidth * 3 / 8;

// What a row on the real display shows: a row of a layer, or an edge line
constexpr uint32_t kWhite = 0xffffff;
constexpr uint32_t kCyan = 0xcccccc;
constexpr uint8_t kMarkerA = 0x11;
constexpr uint8_t kMarkerB = 0x22;

constexpr uint32_t
LayerRow(uint8_t marker, int y)
{
    return marker << 16 | y;
}

// Like the memory LCD, with the row number in the header
class FakeDisplay final : public hal::IRowDisplay
{
public:
    using Frame = Rgb111Frame<hal::kDisplayWidth, hal::kDisplayHeight, 2>;

    FakeDisplay()
    {
        SetRowNumbers();
    }

    void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) final
    {
        REQUIRE(y + height <= kHeight);
        m_frame->WriteRgb565Rows(y, height, rgb565);
    }

    void WriteRgb111Rows(uint16_t y, uint16_t height, const uint8_t* rgb111) final
    {
        REQUIRE(y + height <= kHeight);
        m_frame->WriteRgb111Rows(y, height, rgb111);
    }

    void ShiftRows(uint16_t y, uint16_t height, int16_t distance) final
    {
        REQUIRE(y + height <= kHeight);
        REQUIRE(y + distance >= 0);
        REQUIRE(y + distance + height <= kHeight);
        m_frame->ShiftRows(y, height, distance);
        SetRowNumbers();
    }

    // Only the rows sent are updated, each put in place by its header
    void Flip() final
    {
        m_frame->ForEachChangedRows([this](auto rows) {
            for (auto offset = 0u; offset < rows.size(); offset += Frame::kRowBytes)
            {
                const auto row = rows.subspan(offset).template first<Frame::kRowBytes>();

                m_screen[row[0] | row[1] << 8] = Decode(row.template subspan<2>());
            }
        });
        m_frame->ClearChangedRows();
        flips++;
    }

    // As of the last flip
    const std::vector<uint32_t>& GetScreen() const
    {
        return m_screen;
    }

    int flips {0};

private:
    void SetActive(bool) final
    {
        FAIL("The real display is enabled by its owner");
    }

    void SetRowNumbers()
    {
        m_frame->SetHeaders([](auto y) {
            return Frame::Header {static_cast<uint8_t>(y), static_cast<uint8_t>(y >> 8)};
        });
    }

    static uint32_t Decode(std::span<const uint8_t> pixels)
    {
        if (pixels[0] == 0xff && pixels[1] == 0xff)
        {
            return kWhite;
        }
        if (pixels[0] == 0b01101101 && pixels[1] == 0b10110110)
        {
            return kCyan;
        }

        return LayerRow(pixels[2], pixels[0] | pixels[1] << 8);
    }

    std::unique_ptr<Frame> m_frame {std::make_unique<Frame>()};
    std::vector<uint32_t> m_screen = std::vector<uint32_t>(kHeight);
};

class Fixture
{
public:
    Fixture()
        : sliding(display)
        , layer_a(&sliding.GetFront())
    {
        Draw(sliding.GetFront(), {0, static_cast<uint16_t>(kHeight)});
        // While hidden, like the UI
        Draw(sliding.GetBack(), {0, static_cast<uint16_t>(kHeight)});
    }

    uint8_t Marker(const hal::IRowDisplay& layer) const
    {
        return &layer == layer_a ? kMarkerA : kMarkerB;
    }

    // Like LVGL, which draws the rows of a layer at the same place, visible or not
    void Draw(hal::IRowDisplay& layer, SlidingDisplay::Rows rows)
    {
        std::array<uint8_t, kRowBytes> pixels;

        pixels.fill(Marker(layer));
        for (auto y = rows.y; y < rows.y + rows.height; ++y)
        {
            pixels[0] = y;
            pixels[1] = y >> 8;
            layer.WriteRgb111Rows(y, 1, pixels.data());
        }
    }

    // What the real display shows after a flip
    const std::vector<uint32_t>& Screen()
    {
        sliding.Flip();

        return display.GetScreen();
    }

    // Slide and redraw the revealed rows
    SlidingDisplay::Rows SlideTo(int offset)
    {
        const auto rows = sliding.SetOffset(offset);

        Draw(sliding.GetFront(), rows);

        return rows;
    }

    // The back, the edge lines and then the front
    std::vector<uint32_t> Expected() const
    {
        const int offset = sliding.GetOffset();
        const auto edge = offset == kHeight ? 0 : std::min(offset, 2);
        std::vector<uint32_t> out;

        for (auto y = 0; y < offset - edge; ++y)
        {
            out.push_back(LayerRow(Marker(back()), y));
        }
        for (auto i = 0; i < edge; ++i)
        {
            out.push_back(i == 0 ? kWhite : kCyan);
        }
        for (auto y = offset; y < kHeight; ++y)
        {
            out.push_back(LayerRow(Marker(front()), y - offset));
        }

        return out;
    }

    FakeDisplay display;
    SlidingDisplay sliding;
    const hal::IRowDisplay* layer_a;

private:
    const hal::IRowDisplay& front() const
    {
        return const_cast<SlidingDisplay&>(sliding).GetFront();
    }

    const hal::IRowDisplay& back() const
    {
        return const_cast<SlidingDisplay&>(sliding).GetBack();
    }
};

} // namespace

// Outside of the anonymous namespace, for doctest to find it
static bool
operator==(SlidingDisplay::Rows a, SlidingDisplay::Rows b)
{
    // All empty rows are the same
    return (a.height == 0 && b.height == 0) || (a.y == b.y && a.height == b.height);
}

namespace doctest
{
template <>
struct StringMaker<SlidingDisplay::Rows>
{
    static String convert(const SlidingDisplay::Rows& rows)
    {
        return ("{" + std::to_string(rows.y) + ", " + std::to_string(rows.height) + "}").c_str();
    }
};
} // namespace doctest

TEST_SUITE_BEGIN("sliding_display");

TEST_CASE_FIXTURE(Fixture, "the front covers the back at first")
{
    CHECK(sliding.GetOffset() == 0);
    CHECK(Screen() == Expected());
}

TEST_CASE_FIXTURE(Fixture, "sliding down needs no redraws, since the back is kept")
{
    auto rows = SlideTo(10);

    CHECK(rows.height == 0);
    CHECK(Screen() == Expected());

    rows = SlideTo(25);

    CHECK(rows.height == 0);
    CHECK(Screen() == Expected());
}

TEST_CASE_FIXTURE(Fixture, "sliding up only needs the revealed rows of the front")
{
    SlideTo(100);
    const auto rows = SlideTo(60);

    CHECK(rows == SlidingDisplay::Rows {static_cast<uint16_t>(kHeight - 100), 40});
    CHECK(Screen() == Expected());
}

TEST_CASE_FIXTURE(Fixture, "the edge is a single line at the first row, and gone at the last")
{
    auto rows = SlideTo(1);

    CHECK(rows.height == 0);
    CHECK(Screen()[0] == kWhite);
    CHECK(Screen() == Expected());

    rows = SlideTo(kHeight);

    CHECK(rows.height == 0);
    CHECK(Screen() == Expected());

    rows = SlideTo(kHeight - 5);

    CHECK(rows == SlidingDisplay::Rows {0, 5});
    CHECK(Screen() == Expected());

    rows = SlideTo(0);

    CHECK(rows == SlidingDisplay::Rows {5, static_cast<uint16_t>(kHeight - 5)});
    CHECK(Screen() == Expected());
}

TEST_CASE_FIXTURE(Fixture, "the same offset needs nothing")
{
    SlideTo(50);

    const auto flips = display.flips;
    CHECK(sliding.SetOffset(50).height == 0);
    CHECK(Screen() == Expected());
    CHECK(display.flips == flips + 1);
}

TEST_CASE_FIXTURE(Fixture, "the back is drawn while hidden, and shown as it's revealed")
{
    std::array<uint16_t, hal::kDisplayWidth> white;
    white.fill(0xffff);

    SlideTo(20);
    // Visible, and hidden
    sliding.GetBack().WriteRgb565Rows(10, 1, white.data());
    sliding.GetBack().WriteRgb565Rows(30, 1, white.data());

    auto expected = Expected();
    expected[10] = kWhite;
    CHECK(Screen() == expected);

    SlideTo(0);
    SlideTo(40);
    expected = Expected();
    expected[10] = kWhite;
    expected[30] = kWhite;
    CHECK(Screen() == expected);

    AND_THEN("shifted rows of the back are kept, also where hidden")
    {
        // Rows 30..49 to 10..29, and the rows left behind are redrawn
        sliding.GetBack().ShiftRows(30, 20, -20);
        Draw(sliding.GetBack(), {30, 20});
        SlideTo(kHeight);

        expected = Expected();
        for (auto y = 10; y < 30; ++y)
        {
            expected[y] = y == 10 ? kWhite : LayerRow(kMarkerB, y + 20);
        }
        CHECK(Screen() == expected);
    }
}

TEST_CASE_FIXTURE(Fixture, "the layers clip RGB565 rows and shifts, and leave flips to the owner")
{
    SlideTo(50);

    std::array<uint16_t, hal::kDisplayWidth> white;
    white.fill(0xffff);
    sliding.GetBack().WriteRgb565Rows(10, 1, white.data());
    // Visible, and hidden below the screen
    sliding.GetFront().WriteRgb565Rows(45, 1, white.data());
    sliding.GetFront().WriteRgb565Rows(kHeight - 20, 1, white.data());

    auto expected = Expected();
    expected[10] = kWhite;
    expected[50 + 45] = kWhite;
    CHECK(Screen() == expected);

    // Within the visible part of the front, which starts at 50. The rows left behind are redrawn
    sliding.GetFront().ShiftRows(0, 10, 5);
    Draw(sliding.GetFront(), {0, 5});
    for (auto y = 0; y < 10; ++y)
    {
        expected[50 + 5 + y] = LayerRow(kMarkerA, y);
    }
    CHECK(Screen() == expected);

    const auto flips = display.flips;
    sliding.GetFront().Flip();
    sliding.GetBack().Enable();
    CHECK(display.flips == flips);
    sliding.Flip();
    CHECK(display.flips == flips + 1);
}

TEST_CASE_FIXTURE(Fixture, "slides with several moves between the redraws keep the layers in place")
{
    std::mt19937 rng(4711);
    auto random = [&rng](int min, int max) {
        return std::uniform_int_distribution<int>(min, max)(rng);
    };

    // The rows of the front to redraw, like LVGL's invalidated areas
    std::vector<bool> pending(kHeight);

    for (auto i = 0; i < 500; ++i)
    {
        for (auto moves = random(1, 3); moves > 0; --moves)
        {
            const auto old_offset = static_cast<int>(sliding.GetOffset());
            // Mostly finger moves, sometimes to either end
            const auto offset = random(0, 9) == 0
                                    ? random(0, 1) * kHeight
                                    : std::clamp(old_offset + random(-20, 20), 0, kHeight);

            const auto rows = sliding.SetOffset(offset);

            CHECK(rows.height <= std::max(old_offset - offset, 0));
            std::fill_n(pending.begin() + rows.y, rows.height, true);
        }

        for (auto y = 0; y < kHeight; ++y)
        {
            if (pending[y])
            {
                Draw(sliding.GetFront(), {static_cast<uint16_t>(y), 1});
            }
        }
        std::ranges::fill(pending, false);

        INFO("offset ", sliding.GetOffset());
        REQUIRE(Screen() == Expected());
    }
}

TEST_SUITE_END();
