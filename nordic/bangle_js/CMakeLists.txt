cmake_minimum_required(VERSION 3.28)

# The board definitions (nordic/boards/<vendor>/<board>)
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)

# The C++ standard comes from Kconfig (CONFIG_STD_CPP23), so CMAKE_CXX_STANDARD isn't set
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(akelito_bangle_js LANGUAGES C CXX ASM)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# For app (main.cc) and the targets created below, but not Zephyr itself
include(../../external/libmaelir/cmake/stack_usage.cmake)
stack_usage_analysis(zephyr_final WARNING_LIMIT 1024 COUNT 5 EXISTING_TARGETS app)

add_subdirectory(.. target)

add_library(generated_application_state ALIAS akelito_application_state)
add_library(messages ALIAS akelito_messages)

target_sources(app
PRIVATE
    main.cc
)

target_link_libraries(app
PRIVATE
    application_state
    ble_connection
    ble_server_zephyr
    gadget_bridge
    gpio_zephyr
    hello_thread
    job_pool_thread
    messages
    post_office
    uart_zephyr
)
