#pragma once

#include "calendar.hh"

#include <cstdint>
#include <string>
#include <vector>

/** A line of the calendar screen: text, or a separator between the days */
struct CalendarLine
{
    enum class Type : uint8_t
    {
        kText,
        kLabelText,
        kSeparator,
    };

    std::string text; ///< Empty for separators
    /// The event's color (CalendarEvent::color) for the time line, or 0 (black) for no box
    uint8_t color;
    Type type;

    bool operator==(const CalendarLine& other) const = default;
};

/**
 * @brief The lines of the calendar screen: the rest of today, tomorrow and later, with
 * separators between. Each event is two lines, the time (or date) with the event's color, and
 * the title
 *
 * @param calendar e.g., AS::calendar
 * @param utc the time, e.g., AS::clock
 * @param timezone_minutes the offset from UTC, e.g., AS::timezone
 */
std::vector<CalendarLine>
CalendarLines(const Calendar& calendar, uint32_t utc, int16_t timezone_minutes);
