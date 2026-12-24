#include "message_screen.hh"

#include "message_font.h"
#include "small_numbers_font.h"
#include "small_numbers_font_symbols.hh"
#include "source_color.hh"
#include "time_string.hh"
#include "ui_colors.hh"
#include "ui_style.hh"

#include <cstring>
#include <fmt/format.h>

namespace
{

constexpr auto kPadding = 2;
constexpr auto kSidePadding = 4;

constexpr auto kNudgeDistance = 12;
constexpr auto kSlideTime = 150ms;

// A slide of the bar from where it is. Start it with lv_anim_start()
lv_anim_t
CreateSlide(lv_obj_t* bar, int32_t to_x)
{
    lv_anim_t anim;

    lv_anim_init(&anim);
    lv_anim_set_var(&anim, bar);
    lv_anim_set_exec_cb(&anim,
                        [](void* obj, int32_t x) { lv_obj_set_x(static_cast<lv_obj_t*>(obj), x); });
    lv_anim_set_values(&anim, lv_obj_get_style_x(bar, LV_PART_MAIN), to_x);
    lv_anim_set_duration(&anim, kSlideTime.count());
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);

    return anim;
}

lv_color_t
ToLvColor(SourceColor color)
{
    switch (color)
    {
    case SourceColor::kBlue:
        return ui::kBlue;
    case SourceColor::kGreen:
        return ui::kGreen;
    case SourceColor::kCyan:
        return ui::kCyan;
    case SourceColor::kRed:
        return ui::kRed;
    case SourceColor::kMagenta:
        return ui::kMagenta;
    case SourceColor::kYellow:
        return ui::kYellow;
    case SourceColor::kWhite:
    case SourceColor::kValueCount:
        break;
    }

    return ui::kWhite;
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

MessageScreen::MessageScreen(lv_display_t* display,
                             IScreenNavigator& navigator,
                             os::TimerManager& timer_manager,
                             ApplicationState& state,
                             std::function<void(uint32_t id)> on_dismiss)
    : ScreenBase(display, navigator)
    , m_timer_manager(timer_manager)
    , m_state(state)
    , m_on_dismiss(std::move(on_dismiss))
{
    ui::StyleScreen(m_screen);
    lv_obj_set_style_text_font(m_screen, &message_font, LV_PART_MAIN);
    lv_obj_set_flex_flow(m_screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(m_screen, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(m_screen, 0, LV_PART_MAIN);

    m_header = ui::CreateContainer(m_screen);
    lv_obj_set_size(m_header, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(m_header, ui::kBlack, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_header, LV_OPA_COVER, LV_PART_MAIN);

    // The clock and the title, centered. In the color of the source
    m_bar = ui::CreateContainer(m_header);
    lv_obj_set_size(m_bar, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(m_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_flex_flow(m_bar, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(m_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(m_bar, kPadding, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(m_bar, kSidePadding, LV_PART_MAIN);
    lv_obj_set_style_pad_row(m_bar, 0, LV_PART_MAIN);

    // Shows the call icon instead during calls
    m_clock_label = ui::CreateLabel(m_bar, &small_numbers_font, "--:--");

    m_title_label = ui::CreateLabel(m_bar);
    // One line, ending with "..." if too long. The height must be fixed for that
    lv_obj_set_size(m_title_label, lv_pct(100), lv_font_get_line_height(&message_font));
    lv_obj_set_style_text_align(m_title_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(m_title_label, LV_LABEL_LONG_MODE_DOTS);

    // The number of other messages, in the corner beside the clock
    m_count_label = ui::CreateLabel(m_bar);
    lv_obj_set_floating(m_count_label, true);
    lv_obj_align(m_count_label, LV_ALIGN_TOP_RIGHT, 0, 0);

    // The rest of the screen, under the header, scrolled by dragging
    m_body = ui::CreateContainer(m_screen);
    lv_obj_set_width(m_body, lv_pct(100));
    lv_obj_set_flex_grow(m_body, 1);
    lv_obj_set_style_bg_color(m_body, ui::kBlack, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_body, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scroll_dir(m_body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(m_body, LV_SCROLLBAR_MODE_OFF);

    m_body_label = ui::CreateLabel(m_body);
    lv_obj_set_size(m_body_label, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(m_body_label, kPadding, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(m_body_label, kSidePadding, LV_PART_MAIN);
    lv_label_set_long_mode(m_body_label, LV_LABEL_LONG_MODE_WRAP);
}

void
MessageScreen::SetMessages(std::span<const MSG::message> messages)
{
    m_messages = messages;
    // A drag of the previous message must not dismiss this one
    ResetBar();
    if (m_messages.empty())
    {
        return;
    }

    const auto& newest = m_messages.back();
    const auto color = SourceToColor(newest.source);
    const auto text_color = IsLight(color) ? ui::kBlack : ui::kWhite;

    lv_obj_set_style_bg_color(m_bar, ToLvColor(color), LV_PART_MAIN);
    // Covered, but it's what the indicators adapt to
    lv_obj_set_style_bg_color(m_screen, ToLvColor(color), LV_PART_MAIN);
    for (auto label : {m_clock_label, m_title_label, m_count_label})
    {
        lv_obj_set_style_text_color(label, text_color, LV_PART_MAIN);
    }

    lv_label_set_text(m_title_label, newest.title.c_str());
    lv_label_set_text(m_body_label, newest.body.c_str());
    lv_obj_scroll_to_y(m_body, 0, LV_ANIM_OFF);
    // A drag continued from the previous message would jump
    m_drag_scroller.Cancel();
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

    if (m_header_dragger.IsDragging() && m_state.Get<AS::screen_locked>())
    {
        // There are no more touch events
        m_header_dragger.Cancel();
        SlideBarBack();
    }

    return std::nullopt;
}

void
MessageScreen::HandleInput(const hal::IInput::Event& event)
{
    // Nothing to do until the next message is shown
    if (m_messages.empty() || m_dismissed_id)
    {
        return;
    }

    if (const auto drag = m_header_dragger.OnInput(event, lv_obj_get_height(m_header)))
    {
        HandleBarDrag(*drag);
        return;
    }

    ui::DragScroll(m_body, m_drag_scroller, event);

    const auto swipe = m_swipe_detector.OnInput(event);
    if (swipe == SwipeDetector::Direction::kLeft || swipe == SwipeDetector::Direction::kRight)
    {
        NudgeBar();
    }
}

void
MessageScreen::OnDeactivation()
{
    ResetBar();
}

void
MessageScreen::HandleBarDrag(const HeaderDragger::Drag& drag)
{
    // Grabbed while sliding back, or nudged
    lv_anim_delete(m_bar, nullptr);
    lv_obj_set_x(m_bar, -drag.offset);

    switch (drag.state)
    {
    case HeaderDragger::State::kDragging:
        break;
    case HeaderDragger::State::kReleasedBack:
        if (drag.offset < kNudgeDistance)
        {
            // A tap, or dragged the wrong way
            NudgeBar();
        }
        else
        {
            SlideBarBack();
        }
        break;
    case HeaderDragger::State::kReleasedOut:
        SlideBarOut();
        break;
    }
}

void
MessageScreen::ResetBar()
{
    m_header_dragger.Cancel();
    m_dismissed_id = std::nullopt;
    m_dismiss_timer = nullptr;
    lv_anim_delete(m_bar, nullptr);
    lv_obj_set_x(m_bar, 0);
}

void
MessageScreen::SlideBarBack()
{
    auto anim = CreateSlide(m_bar, 0);

    lv_anim_start(&anim);
}

void
MessageScreen::SlideBarOut()
{
    m_dismissed_id = m_messages.back().id;

    auto anim = CreateSlide(m_bar, -lv_obj_get_width(m_header));

    lv_anim_set_user_data(&anim, this);
    lv_anim_set_completed_cb(&anim, [](lv_anim_t* a) {
        auto self = static_cast<MessageScreen*>(lv_anim_get_user_data(a));

        // Since this is in the LVGL refresh. It also wakes the thread, to redraw
        self->m_dismiss_timer = self->m_timer_manager.Defer([self]() {
            // Updates the messages (which resets the bar), and pops the screen if there are no more
            self->m_on_dismiss(*self->m_dismissed_id);

            return std::nullopt;
        });
    });
    lv_anim_start(&anim);
}

void
MessageScreen::NudgeBar()
{
    // Might already be sliding
    ResetBar();

    auto anim = CreateSlide(m_bar, -kNudgeDistance);

    lv_anim_set_reverse_duration(&anim, kSlideTime.count());
    lv_anim_start(&anim);
}
