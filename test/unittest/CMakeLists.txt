cmake_minimum_required (VERSION 3.21)
project (unittest_akelito LANGUAGES CXX C ASM)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 23)

# Enable sanitizers in debug builds
add_compile_options(-fsanitize=address,undefined -g)
add_link_options(-fsanitize=address,undefined -g)

enable_testing()

set(TOP ${CMAKE_CURRENT_LIST_DIR}/../../)

add_subdirectory(${TOP} akelito)

# Also with what the tests link, e.g., the parameters for libmaelir's application state tests
add_library(generated_application_state ALIAS akelito_application_state)
add_library(messages ALIAS akelito_messages)
application_state_programs(generated_application_state unittest_akelito)

# After the aliases above, so that the libmaelir tests use the akelito state and messages (which
# include the common ones) instead of defining their own
add_subdirectory(${TOP}/external/libmaelir/test/unittest libmaelir_unittests)

# PNGdec does unaligned accesses on purpose
target_compile_options(pngdec_zlib PRIVATE -fno-sanitize=alignment)
target_compile_options(pngdec PRIVATE -fno-sanitize=alignment)

add_library(filesystem_implementation ALIAS mock_filesystem)
add_library(https_client_implementation ALIAS mock_https_client)
if(NOT TARGET display_properties)
    add_library(display_properties ALIAS display_800x800)
endif()



add_executable(unittest_akelito
    main.cc
    test_accelerometer_handler.cc
    test_application_validator.cc
    test_backlight_power_link.cc
    test_battery_monitor.cc
    test_calendar_lines.cc
    test_casic.cc
    test_clock_screen.cc
    test_demo_app.cc
    test_drag_scroller.cc
    test_gps_reader.cc
    test_gps_screen.cc
    test_header_dragger.cc
    test_input.cc
    test_menu_screen.cc
    test_message_screen.cc
    test_navigation_handler.cc
    test_night_mode_handler.cc
    test_position_averager.cc
    test_position_offset.cc
    test_screen_dragger.cc
    test_screen_slide.cc
    test_screen_stack.cc
    test_sliding_display.cc
    test_storage.cc
    test_swipe_detector.cc
    test_touch_tracker.cc
    test_track_bitmap.cc
    test_track_recorder.cc
    test_ui_display.cc
    test_update_screen.cc
    test_user_interface.cc
    test_vibration.cc
    test_vibrator_handler.cc
    test_workout_handler.cc
    test_workout_mode_screen.cc
)

# The screens are internal to the user interface
target_include_directories(unittest_akelito
PRIVATE
    ${TOP}/src/user_interface
)

target_link_libraries(unittest_akelito
    accelerometer_handler
    application_state
    application_validator
    backlight_power_link
    battery_monitor
    demo_app
    gps_reader
    icons_font_library
    input
    mock_filesystem
    navigation_handler
    night_mode_handler
    os_unittest
    position_averager
    position_offset
    rgb111_frame
    storage
    track_bitmap
    track_recorder
    user_interface
    vibrator_handler
    workout_handler

    doctest::doctest
    trompeloeil::trompeloeil
)
add_test(NAME unittest_akelito COMMAND unittest_akelito)
