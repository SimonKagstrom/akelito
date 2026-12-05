include(FetchContent)

FetchContent_Declare(
  chivo_fonts
  GIT_REPOSITORY https://github.com/Omnibus-Type/Chivo.git
  GIT_TAG        384c6d3ad00f76be6f76f998a310335e3eb460a2
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(chivo_fonts)

set(GENERAL_FONT "${chivo_fonts_SOURCE_DIR}/fonts/Chivo/ttf/Chivo-Medium.ttf")
set(NUMBERS_FONT "${chivo_fonts_SOURCE_DIR}/fonts/Chivo Mono/ttf/ChivoMono-Medium.ttf")

# Font with size 22, containing all ASCII characters (0x20...0x7F) and some extra symbols.
convert_font(font_22
    ${GENERAL_FONT}
    22
    # ASCII, Latin-1 (Western European) and Latin Extended-A (Central European, Baltic,
    # Turkish), plus Romanian ȘșȚț. Chivo lacks the dot operator ⋅ (U+22C5, used by e.g.
    # Google Calendar), so render it with the middle dot · (U+B7) glyph
    0x20-0x7F,0xA0-0x17F,0x218-0x21B,0xB7=>0x22C5
    # Typographic quotes/dashes, bullet, ellipsis, euro
    "–—‘’‚“”„•…€"
)

add_library(user_interface EXCLUDE_FROM_ALL
    screen_stack.cc
    screens/clock_screen.cc
    user_interface.cc
)

target_include_directories(user_interface
PUBLIC
    include
)

target_link_libraries(user_interface
PUBLIC
    application_state
    base_thread
    display_properties
    etl::etl
    lvgl
    messages
PRIVATE
    font_22_library
    libmaelir_target
)
