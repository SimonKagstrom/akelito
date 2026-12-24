#include "calendar_screen.hh"

#include "i_display_properties.hh"
#include "message_font.h"
#include "ui_colors.hh"
#include "ui_style.hh"

namespace
{

constexpr auto kDisplay = hal::GetDisplayExtents();

constexpr auto kPadding = 4;
// The separator line is inset from the screen edges, and centered in its own row
constexpr auto kSeparatorInset = 4;
constexpr auto kSeparatorHeight = 7;
// The box in the event's color, left of its time, like on the clock
constexpr auto kBoxRadius = 3;
constexpr auto kBoxGap = 4;

} // namespace

CalendarScreen::CalendarScreen(lv_display_t* display,
                               IScreenNavigator& navigator,
                               ApplicationState& state)
    : ScreenBase(display, navigator)
    , m_state(state)
{
    ui::StyleScreen(m_screen);
    // Unlike the clock, to tell them apart when dragged
    lv_obj_set_style_bg_color(m_screen, ui::kWhite, LV_PART_MAIN);

    // The whole screen, scrolled by dragging
    m_list = ui::CreateContainer(m_screen);
    lv_obj_set_size(m_list, kDisplay.width, kDisplay.height);
    lv_obj_set_flex_flow(m_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_ver(m_list, kPadding, LV_PART_MAIN);
    lv_obj_set_scroll_dir(m_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(m_list, LV_SCROLLBAR_MODE_OFF);
}

std::optional<milliseconds>
CalendarScreen::Update()
{
    auto lines = CalendarLines(
        *m_state.Get<AS::calendar>(), m_state.Get<AS::clock>(), m_state.Get<AS::timezone>());

    if (lines == m_lines)
    {
        return std::nullopt;
    }

    lv_obj_clean(m_list);

    const auto line_height = lv_font_get_line_height(&message_font);

    for (const auto& line : lines)
    {
        if (line.type == CalendarLine::Type::kSeparator)
        {
            auto row = ui::CreateContainer(m_list);
            lv_obj_set_size(row, kDisplay.width, kSeparatorHeight);

            auto separator = ui::CreatePane(row);
            lv_obj_set_size(separator, kDisplay.width - 2 * kSeparatorInset, 1);
            lv_obj_center(separator);
            continue;
        }

        // The event's color box and the time, or only the text
        auto parent = m_list;
        auto width = kDisplay.width - 2 * kPadding;
        if (line.color != 0)
        {
            parent = ui::CreateContainer(m_list);
            lv_obj_set_size(parent, width, line_height);
            lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(
                parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(parent, kBoxGap, LV_PART_MAIN);
            lv_obj_set_style_margin_left(parent, kPadding, LV_PART_MAIN);

            const auto box_size = line_height - 4;
            auto box = ui::CreatePane(parent, kBoxRadius);
            lv_obj_set_size(box, box_size, box_size);
            lv_obj_set_style_bg_color(box, ui::Rgb3Color(line.color), LV_PART_MAIN);
            width -= box_size + kBoxGap;
        }

        // One line, ending with "..." if too long, which needs a fixed size
        auto label = ui::CreateLabel(parent, &message_font, line.text.c_str());

        if (line.type == CalendarLine::Type::kLabelText)
        {
            lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        }

        lv_obj_set_size(label, width, line_height);
        if (parent == m_list)
        {
            lv_obj_set_style_margin_left(label, kPadding, LV_PART_MAIN);
        }
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_color(label, ui::kBlack, LV_PART_MAIN);
    }

    m_lines = std::move(lines);

    return std::nullopt;
}

void
CalendarScreen::HandleInput(const hal::IInput::Event& event)
{
    ui::DragScroll(m_list, m_drag_scroller, event);
}
