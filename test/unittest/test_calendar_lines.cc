#include "calendar_lines.hh"
#include "test.hh"

#include <string>
#include <vector>

namespace
{

constexpr uint32_t kHour = 60 * 60;
constexpr uint32_t kDay = 24 * kHour;
// 2026-12-17 00:00 UTC
constexpr uint32_t kMidnight = 20804 * kDay;
constexpr uint32_t kNow = kMidnight + 16 * kHour;

// The lines as text, with "---" for separators
std::vector<std::string>
LineTexts(const std::vector<CalendarLine>& lines)
{
    std::vector<std::string> out;

    for (const auto& line : lines)
    {
        out.push_back(line.type == CalendarLine::Type::kSeparator ? "---" : line.text);
    }

    return out;
}

std::vector<std::string>
Texts(std::vector<CalendarEvent> events, uint32_t utc = kNow, int16_t timezone = 0)
{
    return LineTexts(CalendarLines(
        Calendar {.events = std::move(events), .updated = kNow - kHour}, utc, timezone));
}

} // namespace

TEST_SUITE_BEGIN("calendar_lines");

TEST_CASE("the calendar lines are empty without a calendar or time")
{
    CHECK(LineTexts(CalendarLines(Calendar {}, kNow, 0)) ==
          std::vector<std::string> {"No calendar"});
    CHECK(Texts({}, 0) == std::vector<std::string> {"No calendar"});
}

TEST_CASE("the calendar lines are split by today, tomorrow and later")
{
    GIVEN("events today, tomorrow and later")
    {
        auto lines = Texts({
            {"Breakfast", kMidnight + 8 * kHour, kHour, 1},
            {"Meeting with Rama", kMidnight + 17 * kHour, kHour, 1},
            {"Lunch", kMidnight + kDay + 12 * kHour, kHour, 2},
            {"Tennis med kungen", kMidnight + kDay + 14 * kHour, kHour, 3},
            {"Christmas eve", kMidnight + 7 * kDay, kDay, 4},
            {"Dentist", kMidnight + 8 * kDay + 9 * kHour + 30 * 60, kHour, 5},
        });

        THEN("ended events are left out, and the days are separated")
        {
            CHECK(lines == std::vector<std::string> {
                               "17:00",
                               "Meeting with Rama",
                               "---",
                               "Tomorrow",
                               "---",
                               "12:00",
                               "Lunch",
                               "14:00",
                               "Tennis med kungen",
                               "---",
                               "2026-12-24",
                               "Christmas eve",
                               "2026-12-25 09:30",
                               "Dentist",
                           });
        }
    }

    GIVEN("nothing more today, and nothing tomorrow")
    {
        auto lines = Texts({
            {"Breakfast", kMidnight + 8 * kHour, kHour, 1},
            {"New years eve", kMidnight + 14 * kDay, kDay, 4},
        });

        THEN("today says so, and tomorrow is left out")
        {
            CHECK(lines == std::vector<std::string> {
                               "No more today",
                               "---",
                               "2026-12-31",
                               "New years eve",
                           });
        }
    }

    GIVEN("only an event tomorrow")
    {
        auto lines = Texts({{"Lunch", kMidnight + kDay + 12 * kHour, kHour, 2}});

        THEN("there's nothing after tomorrow")
        {
            CHECK(lines == std::vector<std::string> {
                               "No more today",
                               "---",
                               "Tomorrow",
                               "---",
                               "12:00",
                               "Lunch",
                           });
        }
    }
}

TEST_CASE("ongoing and all-day calendar events")
{
    auto lines = Texts({
        {"Vacation", kMidnight - 2 * kDay, 4 * kDay, 1},
        {"Meeting", kNow - kHour / 2, kHour, 2},
        {"Birthday", kMidnight + kDay, kDay, 3},
    });

    CHECK(lines == std::vector<std::string> {
                       "All day",
                       "Vacation",
                       "Now",
                       "Meeting",
                       "---",
                       "Tomorrow",
                       "---",
                       "All day",
                       "Birthday",
                   });
}

TEST_CASE("the calendar time lines have the event colors")
{
    constexpr uint8_t kRed = 0b100;
    constexpr uint8_t kCyan = 0b011;
    constexpr uint8_t kMagenta = 0b101;

    auto lines =
        CalendarLines(Calendar {.events =
                                    {
                                        {"Meeting", kNow + kHour, kHour, kRed},
                                        {"Lunch", kMidnight + kDay + 12 * kHour, kHour, kCyan},
                                        {"Christmas eve", kMidnight + 7 * kDay, kDay, kMagenta},
                                    },
                                .updated = kNow},
                      kNow,
                      0);

    std::vector<uint8_t> colors;
    for (const auto& line : lines)
    {
        colors.push_back(line.color);
    }

    // The time, title, separators and "Tomorrow" have no box
    CHECK(colors == std::vector<uint8_t> {kRed, 0, 0, 0, 0, kCyan, 0, 0, kMagenta, 0});
}

TEST_CASE("the calendar lines are in local time")
{
    // 23:30 local, i.e., the event at 00:30 local is tomorrow
    constexpr int16_t kTimezone = 60;
    const auto now = kMidnight + 22 * kHour + kHour / 2;

    auto lines = Texts({{"Late", kMidnight + 23 * kHour + kHour / 2, kHour, 1}}, now, kTimezone);

    CHECK(lines == std::vector<std::string> {
                       "No more today",
                       "---",
                       "Tomorrow",
                       "---",
                       "00:30",
                       "Late",
                   });
}

TEST_SUITE_END();
