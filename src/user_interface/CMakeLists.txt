include(FetchContent)

FetchContent_Declare(
  chivo_fonts
  GIT_REPOSITORY https://github.com/Omnibus-Type/Chivo.git
  GIT_TAG        384c6d3ad00f76be6f76f998a310335e3eb460a2
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(chivo_fonts)

set(GENERAL_FONT "${chivo_fonts_SOURCE_DIR}/fonts/Chivo/ttf/Chivo-Medium.ttf")
set(EXTRABOLD_GENERAL_FONT "${chivo_fonts_SOURCE_DIR}/fonts/Chivo/ttf/Chivo-ExtraBold.ttf")
set(EXTRABOLD_NUMBERS_FONT "${chivo_fonts_SOURCE_DIR}/fonts/Chivo Mono/ttf/ChivoMono-ExtraBold.ttf")
set(MEDIUM_NUMBERS_FONT "${chivo_fonts_SOURCE_DIR}/fonts/Chivo Mono/ttf/ChivoMono-Medium.ttf")

# Font with small size, containing all ASCII characters (0x20...0x7F) and some extra symbols.
# 1 bit, since anti-aliasing gives colored edges on the 8-color display
convert_font_1bit(message_font
    ${GENERAL_FONT}
    16
    # ASCII, Latin-1 (Western European) and Latin Extended-A (Central European, Baltic,
    # Turkish), plus Romanian ȘșȚț. Chivo lacks the dot operator ⋅ (U+22C5, used by e.g.
    # Google Calendar), so render it with the middle dot · (U+B7) glyph
    0x20-0x7F,0xA0-0x17F,0x218-0x21B,0xB7=>0x22C5
    # Typographic quotes/dashes, bullet, ellipsis, euro
    "–—‘’‚“”„•…€"
)


# Big font for only numbers
convert_font_1bit(numbers_font
    ${EXTRABOLD_NUMBERS_FONT}
    60
    0x30-0x39
    "%:./-"
)

# The distance to the next turn, right of the turn symbol, and the distance, time and speed of a
# workout
convert_font_1bit(distance_font
    ${EXTRABOLD_NUMBERS_FONT}
    40
    0x30-0x39
    ".:"
)

# Small font for only numbers. The call icon replaces the clock on the message screen
convert_font_1bit(small_numbers_font
    ${MEDIUM_NUMBERS_FONT}
    16
    0x30-0x39
    "%:./-"
    ICONS call
)

# The pace and steps of a workout, or the distance when cycling. Not monospaced, since the narrow
# colon and dot make room for the track
convert_font_1bit(workout_font
    ${EXTRABOLD_GENERAL_FONT}
    24
    0x30-0x39
    ":-."
)

convert_font_1bit(gps_status_font
    ${MEDIUM_NUMBERS_FONT}
    22
    ""
    "GPS off Searching..."
)

# The weather conditions (WeatherCondition), with night variants
convert_material_symbols(icons_font 48 1
    ICONS
        sunny clear_night partly_cloudy_day partly_cloudy_night cloud cloudy_filled foggy air
        rainy_light rainy rainy_heavy rainy_snow weather_snowy thunderstorm
        # The incoming call screen, and the call indicator on the clock
        call
        # The GPS status, on the clock and the GPS screen
        location_off location_on not_listed_location wrong_location
        # The GPS screen
        pause play_arrow stop
        # The menu screen
        info mobile_sound settings system_update_alt
        # The workout mode screen
        close directions_bike directions_run raw_on
)

# Before the values of a workout
convert_material_symbols(workout_icons_font 22 1
    ICONS
        measuring_tape speed steps
)

convert_material_symbols(icons_font_big 90 1
    ICONS
        # The turn symbols (TurnSymbol)
        location_on straight turn_right turn_left turn_sharp_right turn_sharp_left
        turn_slight_right turn_slight_left u_turn_right u_turn_left ramp_right ramp_left
        fork_right fork_left roundabout_right roundabout_left merge
        # The night screen
        bedtime
)

add_library(user_interface EXCLUDE_FROM_ALL
    calendar_lines.cc
    clock_label.cc
    header_dragger.cc
    indicators.cc
    screen_dragger.cc
    screen_slide.cc
    screen_stack.cc
    screens/button_grid_screen.cc
    screens/calendar_screen.cc
    screens/clock_screen.cc
    screens/dismissible_screen.cc
    screens/gps_screen.cc
    screens/hourly_histogram_screen.cc
    screens/incoming_call_screen.cc
    screens/menu_screen.cc
    screens/message_screen.cc
    screens/night_screen.cc
    screens/settings_screen.cc
    screens/update_screen.cc
    screens/workout_mode_screen.cc
    sliding_display.cc
    track_view.cc
    ui_display.cc
    ui_style.cc
    user_interface.cc
)

target_include_directories(user_interface
PUBLIC
    include
PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(user_interface
PUBLIC
    application_state
    base_thread
    display_properties
    etl::etl
    lvgl
    messages
    rgb111_frame
PRIVATE
    distance_font_library
    gps_status_font_library
    icons_font_big_library
    icons_font_library
    libmaelir_target
    message_font_library
    numbers_font_library
    ota_application_state
    small_numbers_font_library
    workout_font_library
    workout_icons_font_library
)
