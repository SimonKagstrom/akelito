#include "message_screen.hh"

#include "i_display_properties.hh"
#include "message_font.h"
#include "ui_style.hh"

#include <algorithm>
#include <fmt/format.h>

namespace
{

constexpr auto kRowPadding = 2;
constexpr auto kRowRadius = 6;
// Keeps the text clear of the rounded corners
constexpr auto kRowSidePadding = 4;
constexpr auto kRowBorderWidth = 1;
// The open end of a row continues outside the screen by this, to hide its corners and border
constexpr auto kRowOverhang = kRowRadius + kRowBorderWidth;

// Pure colors, which the 8-color display shows as they are
const auto kSourceBackground = lv_color_make(0, 0, 255);
const auto kTitleBackground = lv_color_make(0, 0, 255);

} // namespace

MessageScreen::MessageScreen(IScreenNavigator& navigator,
                             std::function<void(uint32_t id)> on_dismiss)
    : ScreenBase(navigator)
    , m_on_dismiss(std::move(on_dismiss))
{
    ui::StyleScreen(m_screen);
    lv_obj_set_style_text_font(m_screen, &message_font, LV_PART_MAIN);
    lv_obj_set_flex_flow(m_screen, LV_FLEX_FLOW_COLUMN);
    // A small gap between the rows, to show their borders
    lv_obj_set_style_pad_all(m_screen, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(m_screen, kRowPadding, LV_PART_MAIN);

    // The origin comes in from the right, with the message count at its end
    auto source_row = CreateRow(kSourceBackground, OpenSide::kRight);
    lv_obj_set_flex_flow(source_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        source_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    m_source_label = ui::CreateLabel(source_row);
    lv_obj_set_flex_grow(m_source_label, 1);
    lv_label_set_long_mode(m_source_label, LV_LABEL_LONG_MODE_DOTS);
    m_count_label = ui::CreateLabel(source_row);

    // The title comes in from the left. A single line, so that the rows have the same height
    auto title_row = CreateRow(kTitleBackground, OpenSide::kLeft);
    m_title_label = ui::CreateLabel(title_row);
    // A fixed height, since the dots are only added when the text doesn't fit
    lv_obj_set_size(m_title_label, lv_pct(100), lv_font_get_line_height(&message_font));
    lv_obj_set_style_text_color(m_title_label, lv_color_white(), LV_PART_MAIN);
    lv_label_set_long_mode(m_title_label, LV_LABEL_LONG_MODE_DOTS);

    // The rest of the screen, scrolled a page at a time by swipes
    m_body = ui::CreateContainer(m_screen);
    lv_obj_set_width(m_body, lv_pct(100));
    lv_obj_set_flex_grow(m_body, 1);
    lv_obj_set_scroll_dir(m_body, LV_DIR_VER);

    m_body_label = ui::CreateLabel(m_body);
    lv_obj_set_size(m_body_label, lv_pct(100), LV_SIZE_CONTENT);
    // Aligned with the text of the rows
    lv_obj_set_style_pad_ver(m_body_label, kRowPadding, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(m_body_label, kRowSidePadding, LV_PART_MAIN);
    lv_label_set_long_mode(m_body_label, LV_LABEL_LONG_MODE_WRAP);
}

void
MessageScreen::ScrollPage(int direction)
{
    // Whole lines, so that the top line isn't cut. Keep the last line of the previous page
    // visible, for context
    const auto line_height = lv_font_get_line_height(&message_font);
    const auto visible_lines = lv_obj_get_content_height(m_body) / line_height;
    const auto page = std::max(visible_lines - 1, 1) * line_height;

    // Without animation, to redraw the memory LCD only once
    lv_obj_scroll_by_bounded(m_body, 0, -direction * page, LV_ANIM_OFF);
}

lv_obj_t*
MessageScreen::CreateRow(lv_color_t background, OpenSide open_side)
{
    // LVGL rounds all corners, so the open end is placed outside the screen (which clips it)
    auto row = ui::CreatePane(m_screen, kRowRadius);
    const auto open_right = open_side == OpenSide::kRight;

    // The closed end is at the screen edge
    lv_obj_set_size(row, hal::kDisplayWidth + kRowOverhang, LV_SIZE_CONTENT);
    lv_obj_set_style_translate_x(row, open_right ? 0 : -kRowOverhang, LV_PART_MAIN);
    lv_obj_set_style_bg_color(row, background, LV_PART_MAIN);
    lv_obj_set_style_border_color(row, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_width(row, kRowBorderWidth, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(row, kRowPadding, LV_PART_MAIN);

    // The text starts at the same distance from the visible edge on both ends
    lv_obj_set_style_pad_left(row, kRowSidePadding + (open_right ? 0 : kRowOverhang), LV_PART_MAIN);
    lv_obj_set_style_pad_right(
        row, kRowSidePadding + (open_right ? kRowOverhang : 0), LV_PART_MAIN);

    return row;
}

void
MessageScreen::SetMessages(std::span<const MSG::message> messages)
{
    m_messages = messages;
    if (m_messages.empty())
    {
        return;
    }

    const auto& newest = m_messages.back();

    lv_label_set_text(m_source_label, newest.source.c_str());
    lv_label_set_text(m_title_label, newest.title.c_str());
    lv_label_set_text(m_body_label, newest.body.c_str());
    lv_obj_scroll_to_y(m_body, 0, LV_ANIM_OFF);
    if (m_messages.size() > 1)
    {
        lv_label_set_text(m_count_label, fmt::format("+{}", m_messages.size() - 1).c_str());
    }
    else
    {
        lv_label_set_text(m_count_label, "");
    }
}

std::optional<milliseconds>
MessageScreen::Update()
{
    return std::nullopt;
}

void
MessageScreen::HandleInput(const hal::IInput::Event& event)
{
    if (event.type == hal::IInput::EventType::kButtonUp)
    {
        m_on_dismiss(m_messages.back().id);
        return;
    }

    auto swipe = m_swipe_detector.OnInput(event);
    if (!swipe || m_messages.empty())
    {
        return;
    }

    switch (*swipe)
    {
    case SwipeDetector::Direction::kLeft:
        // Updates the messages, and pops the screen if there are no more
        m_on_dismiss(m_messages.back().id);
        break;
    case SwipeDetector::Direction::kUp:
        ScrollPage(1);
        break;
    case SwipeDetector::Direction::kDown:
        ScrollPage(-1);
        break;
    case SwipeDetector::Direction::kRight:
        break;
    }
}
