cmake_minimum_required(VERSION 3.28)

# The updates need MCUboot
if(NOT SYSBUILD)
    message(FATAL_ERROR "Build with west build --sysbuild")
endif()

# The board definitions (zephyr/boards/<vendor>/<board>)
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)

# The C++ standard comes from Kconfig (CONFIG_STD_CPP23), so CMAKE_CXX_STANDARD isn't set
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(akelito_bangle_js LANGUAGES C CXX ASM)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# For app (main.cc) and the targets created below, but not Zephyr itself
include(../../external/libmaelir/cmake/stack_usage.cmake)
stack_usage_analysis(zephyr_final WARNING_LIMIT 1024 COUNT 5 EXISTING_TARGETS app)

add_subdirectory(.. target)

add_library(display_properties ALIAS display_176x176)
add_library(filesystem_implementation ALIAS filesystem_zephyr)
add_library(generated_application_state ALIAS akelito_application_state)
add_library(messages ALIAS akelito_messages)
application_state_programs(generated_application_state app)

target_sources(app
PRIVATE
    main.cc
)

target_link_libraries(app
PRIVATE
    accelerometer_handler
    adc_voltmeter_zephyr
    application_state
    application_validator
    backlight_power_link
    battery_monitor
    ble_connection
    ble_server_zephyr
    button_debouncer
    clock_handler
    display_lpm013m126
    filesystem
    gadget_bridge
    git_version_header
    gpio_zephyr
    gps_reader
    hourly_histogram
    hourly_histogram_threads
    i2c_zephyr
    idle_watchdog_zephyr
    input
    job_pool_thread
    kx022
    messages
    night_mode_handler
    nvm_zephyr
    ota_updater
    ota_updater_mcumgr_zephyr
    post_office
    pwm_display_brightness
    pwm_zephyr
    storage
    touch_cst8xx
    track_recorder
    uart_zephyr
    user_interface
    vibrator_handler
    wakeup_histogram_zephyr
    workout_handler
)
