#include "calendar_lines.hh"

#include "time_string.hh"

#include <algorithm>
#include <iterator>

namespace
{

void
AddLabel(std::vector<CalendarLine>& lines, std::string text)
{
    lines.push_back({.text = std::move(text), .color = 0, .type = CalendarLine::Type::kLabelText});
}

void
AddText(std::vector<CalendarLine>& lines, std::string text, uint8_t color = 0)
{
    lines.push_back({.text = std::move(text), .color = color, .type = CalendarLine::Type::kText});
}

void
AddSeparator(std::vector<CalendarLine>& lines)
{
    lines.push_back({.text = {}, .color = 0, .type = CalendarLine::Type::kSeparator});
}

void
Append(std::vector<CalendarLine>& lines, std::vector<CalendarLine>& other)
{
    lines.insert(
        lines.end(), std::make_move_iterator(other.begin()), std::make_move_iterator(other.end()));
}

} // namespace

std::vector<CalendarLine>
CalendarLines(const Calendar& calendar, uint32_t utc, int16_t timezone_minutes)
{
    std::vector<CalendarLine> lines;

    if (calendar.updated == 0 || utc == 0)
    {
        AddText(lines, "No calendar");
        return lines;
    }

    const auto today = ToLocalTime(utc, timezone_minutes).day;
    std::vector<CalendarLine> today_lines;
    std::vector<CalendarLine> tomorrow_lines;
    std::vector<CalendarLine> later_lines;

    for (const auto& event : calendar.events)
    {
        if (static_cast<uint64_t>(event.start) + event.duration <= utc)
        {
            continue;
        }

        // Ongoing events, which may have started an earlier day, are today
        const auto day = ToLocalTime(std::max(event.start, utc), timezone_minutes).day;
        const auto all_day = event.IsAllDay(timezone_minutes);

        if (day <= today)
        {
            AddText(today_lines,
                    all_day                ? std::string("All day")
                    : event.IsOngoing(utc) ? std::string("Now")
                                           : ClockToString(event.start, timezone_minutes),
                    event.color);
            AddText(today_lines, event.title);
        }
        else if (day == today + 1)
        {
            AddText(tomorrow_lines,
                    all_day ? std::string("All day") : ClockToString(event.start, timezone_minutes),
                    event.color);
            AddText(tomorrow_lines, event.title);
        }
        else
        {
            auto date = ClockToIsoDateString(event.start, timezone_minutes);
            if (!all_day)
            {
                date += " " + ClockToString(event.start, timezone_minutes);
            }
            AddText(later_lines, std::move(date), event.color);
            AddText(later_lines, event.title);
        }
    }

    if (today_lines.empty())
    {
        AddText(lines, "No more today");
    }
    Append(lines, today_lines);

    if (!tomorrow_lines.empty())
    {
        AddSeparator(lines);
        AddLabel(lines, "Tomorrow");
        AddSeparator(lines);
        Append(lines, tomorrow_lines);
    }

    if (!later_lines.empty())
    {
        AddSeparator(lines);
        Append(lines, later_lines);
    }

    return lines;
}
