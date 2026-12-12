#include "message_screen.hh"

#include "message_font.h"
#include "small_numbers_font.h"
#include "small_numbers_font_symbols.hh"
#include "source_color.hh"
#include "time_string.hh"
#include "ui_style.hh"

#include <algorithm>
#include <cstring>
#include <fmt/format.h>

namespace
{

constexpr auto kPadding = 2;
constexpr auto kSidePadding = 4;

lv_color_t
ToLvColor(SourceColor color)
{
    // Pure colors, which the 8-color display shows as they are
    switch (color)
    {
    case SourceColor::kBlue:
        return lv_color_make(0, 0, 255);
    case SourceColor::kGreen:
        return lv_color_make(0, 255, 0);
    case SourceColor::kCyan:
        return lv_color_make(0, 255, 255);
    case SourceColor::kRed:
        return lv_color_make(255, 0, 0);
    case SourceColor::kMagenta:
        return lv_color_make(255, 0, 255);
    case SourceColor::kYellow:
        return lv_color_make(255, 255, 0);
    case SourceColor::kWhite:
    case SourceColor::kValueCount:
        break;
    }

    return lv_color_white();
}

// Only when changed, since setting the text redraws the label
void
SetTextIfChanged(lv_obj_t* label, const std::string& text)
{
    if (std::strcmp(lv_label_get_text(label), text.c_str()) != 0)
    {
        lv_label_set_text(label, text.c_str());
    }
}

} // namespace

MessageScreen::MessageScreen(IScreenNavigator& navigator,
                             os::TimerManager& timer_manager,
                             ApplicationState& state,
                             std::function<void(uint32_t id)> on_dismiss)
    : ScreenBase(navigator)
    , m_timer_manager(timer_manager)
    , m_state(state)
    , m_on_dismiss(std::move(on_dismiss))
{
    ui::StyleScreen(m_screen);
    lv_obj_set_style_text_font(m_screen, &message_font, LV_PART_MAIN);
    lv_obj_set_flex_flow(m_screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(m_screen, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(m_screen, 0, LV_PART_MAIN);

    // The clock and the title, centered, on the color of the source
    m_header = ui::CreatePane(m_screen);
    lv_obj_set_size(m_header, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(m_header, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        m_header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(m_header, kPadding, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(m_header, kSidePadding, LV_PART_MAIN);
    lv_obj_set_style_pad_row(m_header, 0, LV_PART_MAIN);

    // Shows the call icon instead during calls
    m_clock_label = ui::CreateLabel(m_header, &small_numbers_font, "--:--");

    m_title_label = ui::CreateLabel(m_header);
    // One line, ending with "..." if too long. The height must be fixed for that
    lv_obj_set_size(m_title_label, lv_pct(100), lv_font_get_line_height(&message_font));
    lv_obj_set_style_text_align(m_title_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(m_title_label, LV_LABEL_LONG_MODE_DOTS);

    // The number of other messages, in the corner beside the clock
    m_count_label = ui::CreateLabel(m_header);
    lv_obj_set_floating(m_count_label, true);
    lv_obj_align(m_count_label, LV_ALIGN_TOP_RIGHT, 0, 0);

    // The rest of the screen, scrolled a page at a time by swipes
    m_body = ui::CreateContainer(m_screen);
    lv_obj_set_width(m_body, lv_pct(100));
    lv_obj_set_flex_grow(m_body, 1);
    lv_obj_set_scroll_dir(m_body, LV_DIR_VER);

    m_body_label = ui::CreateLabel(m_body);
    lv_obj_set_size(m_body_label, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(m_body_label, kPadding, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(m_body_label, kSidePadding, LV_PART_MAIN);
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

void
MessageScreen::SetMessages(std::span<const MSG::message> messages)
{
    m_messages = messages;
    if (m_messages.empty())
    {
        return;
    }

    const auto& newest = m_messages.back();
    const auto color = SourceToColor(newest.source);
    const auto text_color = IsLight(color) ? lv_color_black() : lv_color_white();

    lv_obj_set_style_bg_color(m_header, ToLvColor(color), LV_PART_MAIN);
    for (auto label : {m_clock_label, m_title_label, m_count_label})
    {
        lv_obj_set_style_text_color(label, text_color, LV_PART_MAIN);
    }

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

    // Scroll by default and left-align to avoid a jump when it reverts from scrolling
    lv_obj_set_style_text_align(m_title_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_label_set_long_mode(m_title_label, LV_LABEL_LONG_MODE_SCROLL);
    m_scroll_timer = m_timer_manager.StartTimer(5s, [this]() {
        auto anim = lv_anim_get(m_title_label, nullptr);

        std::optional<milliseconds> next_wakeup = milliseconds(LV_DEF_REFR_PERIOD);
        if (!anim || anim->current_value == 0)
        {
            lv_label_set_long_mode(m_title_label, LV_LABEL_LONG_MODE_DOTS);

            next_wakeup = std::nullopt;
        }

        return next_wakeup;
    });
}

std::optional<milliseconds>
MessageScreen::Update()
{
    // The call icon is in the same font, so it replaces the time
    if (m_state.Get<AS::call_ongoing>())
    {
        SetTextIfChanged(m_clock_label, small_numbers_font_symbols::kCall);
    }
    // Zero until a time has been received
    else if (auto utc = m_state.Get<AS::clock>(); utc != 0)
    {
        SetTextIfChanged(m_clock_label, ClockToString(utc, m_state.Get<AS::timezone>()));
    }
    else
    {
        SetTextIfChanged(m_clock_label, "--:--");
    }

    return std::nullopt;
}

void
MessageScreen::HandleInput(const hal::IInput::Event& event)
{
    if (m_messages.empty())
    {
        return;
    }

    if (event.type == hal::IInput::EventType::kButtonUp)
    {
        m_on_dismiss(m_messages.back().id);
        return;
    }

    auto swipe = m_swipe_detector.OnInput(event);
    if (!swipe)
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
