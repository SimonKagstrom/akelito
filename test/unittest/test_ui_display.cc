#include "rgb111_frame.hh"
#include "test.hh"
#include "ui_display.hh"

#include <array>
#include <cstdlib>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace
{

constexpr auto kWidth = 176;
constexpr auto kHeight = 176;
// Above the scrolled list, like the header of the message screen
constexpr auto kHeaderHeight = 30;
constexpr auto kLines = 40;

// Only a background, or none
lv_obj_t*
CreateBox(lv_obj_t* parent, std::optional<lv_color_t> color = std::nullopt)
{
    auto box = lv_obj_create(parent);

    lv_obj_remove_style_all(box);
    if (color)
    {
        lv_obj_set_style_bg_color(box, *color, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(box, LV_OPA_COVER, LV_PART_MAIN);
    }

    return box;
}

lv_obj_t*
CreateDot(lv_display_t* display, int y)
{
    auto dot = CreateBox(lv_display_get_layer_top(display), lv_color_white());

    lv_obj_set_size(dot, 7, 7);
    lv_obj_set_pos(dot, kWidth - 7, y);

    return dot;
}

// Like the memory LCD: only the sent rows are updated, each put in place by its row number
class FakeRowDisplay final : public hal::IRowDisplay
{
public:
    using Frame = Rgb111Frame<kWidth, kHeight, 1>;

    FakeRowDisplay()
    {
        SetRowNumbers();
    }

    void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) final
    {
        REQUIRE(y + height <= kHeight);
        m_frame.WriteRgb565Rows(y, height, rgb565);
        rendered += height;
    }

    void WriteRgb111Rows(uint16_t y, uint16_t height, const uint8_t* rgb111) final
    {
        REQUIRE(y + height <= kHeight);
        m_frame.WriteRgb111Rows(y, height, rgb111);
    }

    void ShiftRows(uint16_t y, uint16_t height, int16_t distance) final
    {
        REQUIRE(y + height <= kHeight);
        REQUIRE(y + distance >= 0);
        REQUIRE(y + distance + height <= kHeight);
        m_frame.ShiftRows(y, height, distance);
        SetRowNumbers();
    }

    void Flip() final
    {
        m_frame.ForEachChangedRows([this](auto rows) {
            for (auto offset = 0u; offset < rows.size(); offset += Frame::kRowBytes)
            {
                const auto y = rows[offset];

                std::copy_n(rows.begin() + offset + 1,
                            Frame::kPixelBytes,
                            panel.begin() + y * Frame::kPixelBytes);
            }
        });
        m_frame.ClearChangedRows();
    }

    // What the panel shows, as of the last flip
    std::vector<uint8_t> panel = std::vector<uint8_t>(kHeight * Frame::kPixelBytes);
    // Rows written by LVGL
    int rendered {0};

private:
    void SetActive(bool) final
    {
        FAIL("Not used");
    }

    void SetRowNumbers()
    {
        m_frame.SetHeaders([](auto y) { return Frame::Header {static_cast<uint8_t>(y)}; });
    }

    Frame m_frame;
};

class Fixture
{
public:
    Fixture()
    {
        static const auto initialized = []() {
            lv_init();
            return true;
        }();
        (void)initialized;

        display = ui::CreateRowDisplay(rows, buffer, kWidth, kHeight);
        auto screen = ui::CreateScreen(display);
        lv_obj_set_style_bg_color(screen, lv_color_black(), LV_PART_MAIN);

        auto header = CreateBox(screen, lv_color_white());
        lv_obj_set_size(header, kWidth, kHeaderHeight);

        list = CreateBox(screen);
        lv_obj_set_pos(list, 0, kHeaderHeight);
        lv_obj_set_size(list, kWidth, kHeight - kHeaderHeight);
        lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scroll_dir(list, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);

        for (auto i = 0; i < kLines; ++i)
        {
            labels[i] = lv_label_create(list);
            lv_label_set_text(labels[i], ("Line " + std::to_string(i)).c_str());
            lv_obj_set_style_text_color(
                labels[i], i % 2 ? lv_color_hex(0xff0000) : lv_color_hex(0x00ff00), LV_PART_MAIN);
        }

        lv_screen_load(screen);
        Refresh();
        rows.rendered = 0;
    }

    ~Fixture()
    {
        lv_display_delete(display);
    }

    void Refresh()
    {
        lv_refr_now(display);
        rows.Flip();
    }

    int MaxScroll() const
    {
        return lv_obj_get_scroll_y(list) + lv_obj_get_scroll_bottom(list);
    }

    // Scroll, and return the distance
    int ScrollTo(int y)
    {
        const auto old_y = lv_obj_get_scroll_y(list);

        ui::ScrollToY(list, y);

        return lv_obj_get_scroll_y(list) - old_y;
    }

    // The first row which differs from a full redraw, or -1 if none
    int FirstDifferenceFromRedraw()
    {
        const auto shown = rows.panel;

        lv_obj_invalidate(lv_display_get_screen_active(display));
        Refresh();

        for (auto y = 0; y < kHeight; ++y)
        {
            const auto offset = y * FakeRowDisplay::Frame::kPixelBytes;

            if (!std::equal(shown.begin() + offset,
                            shown.begin() + offset + FakeRowDisplay::Frame::kPixelBytes,
                            rows.panel.begin() + offset))
            {
                return y;
            }
        }

        return -1;
    }

    FakeRowDisplay rows;
    alignas(LV_DRAW_BUF_ALIGN) std::array<uint16_t, kWidth * 16> buffer {};
    lv_display_t* display {nullptr};
    lv_obj_t* list {nullptr};
    std::array<lv_obj_t*, kLines> labels {};
};

} // namespace

TEST_SUITE_BEGIN("ui_display");

TEST_CASE_FIXTURE(Fixture, "scrolling moves the kept rows, and only redraws the revealed ones")
{
    REQUIRE(MaxScroll() > 200);

    WHEN("scrolled down")
    {
        REQUIRE(ScrollTo(10) == 10);
        Refresh();

        THEN("the rows revealed at the bottom are redrawn")
        {
            CHECK(rows.rendered == 10);
            CHECK(FirstDifferenceFromRedraw() == -1);
        }
    }

    WHEN("scrolled down and then up")
    {
        ScrollTo(30);
        Refresh();
        rows.rendered = 0;

        REQUIRE(ScrollTo(23) == -7);
        Refresh();

        THEN("the rows revealed at the top are redrawn")
        {
            CHECK(rows.rendered == 7);
            CHECK(FirstDifferenceFromRedraw() == -1);
        }
    }

    WHEN("scrolled further than the visible part")
    {
        ScrollTo(kHeight - kHeaderHeight + 1);
        Refresh();

        THEN("all of it is redrawn")
        {
            CHECK(rows.rendered == kHeight - kHeaderHeight);
            CHECK(FirstDifferenceFromRedraw() == -1);
        }
    }

    WHEN("scrolled to where it is")
    {
        ScrollTo(0);
        Refresh();

        THEN("nothing is redrawn")
        {
            CHECK(rows.rendered == 0);
        }
    }
}

TEST_CASE_FIXTURE(Fixture, "objects on the top layer stay in place when scrolling under them")
{
    // In the list, and outside of it
    CreateDot(display, 60);
    CreateDot(display, 5);
    // Hidden, so it doesn't need redrawing
    lv_obj_set_hidden(CreateDot(display, 100), true);
    Refresh();
    rows.rendered = 0;

    REQUIRE(ScrollTo(4) == 4);
    Refresh();

    // The revealed rows, and the dot in the list where it is and was moved to
    CHECK(rows.rendered == 4 + 7 + 4);
    CHECK(FirstDifferenceFromRedraw() == -1);

    REQUIRE(ScrollTo(0) == -4);
    Refresh();
    CHECK(FirstDifferenceFromRedraw() == -1);
}

TEST_CASE_FIXTURE(Fixture, "random scrolls and changes look the same as full redraws")
{
    std::mt19937 rng(4711);
    auto random = [&rng](int min, int max) {
        return std::uniform_int_distribution<int>(min, max)(rng);
    };

    CreateDot(display, 90);
    Refresh();

    for (auto i = 0; i < 150; ++i)
    {
        // Several moves between the refreshes, like several touch events
        for (auto moves = random(1, 3); moves > 0; --moves)
        {
            // Changed, but not yet redrawn
            if (random(0, 3) == 0)
            {
                lv_label_set_text(labels[random(0, kLines - 1)], std::to_string(i).c_str());
            }

            const auto y = lv_obj_get_scroll_y(list);
            const auto to = random(0, 9) == 0 ? random(0, MaxScroll())
                                              : std::clamp(y + random(-20, 20), 0, MaxScroll());
            ScrollTo(to);
        }
        Refresh();

        INFO("round ", i);
        REQUIRE(FirstDifferenceFromRedraw() == -1);
    }
}

TEST_SUITE_END();
