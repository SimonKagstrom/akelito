cmake_minimum_required(VERSION 3.21)
project(akelito_qt LANGUAGES CXX C ASM)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 23)

# Qt setup
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Ignore some irritating warnings on MacOS
if(APPLE)
    add_link_options(-Wl,-no_warn_duplicate_libraries)

    # https://stackoverflow.com/questions/4929255/building-static-libraries-on-mac-using-cmake-and-gcc
    set(CMAKE_C_ARCHIVE_CREATE "<CMAKE_AR> Scr <TARGET> <LINK_FLAGS> <OBJECTS>")
    set(CMAKE_CXX_ARCHIVE_CREATE "<CMAKE_AR> Scr <TARGET> <LINK_FLAGS> <OBJECTS>")
    set(CMAKE_C_ARCHIVE_FINISH "<CMAKE_RANLIB> -no_warning_for_no_symbols -c <TARGET>")
    set(CMAKE_CXX_ARCHIVE_FINISH "<CMAKE_RANLIB> -no_warning_for_no_symbols -c <TARGET>")
endif()

add_compile_options(-Wall)

# Enable sanitizers in debug builds
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_options(-fsanitize=address,undefined -g)
    add_link_options(-fsanitize=address,undefined -g)
else()
    add_compile_options(-g)
    add_link_options(-g)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets)
# For the motor sound. E.g., qt6-multimedia-dev on Ubuntu
find_package(Qt6 OPTIONAL_COMPONENTS Multimedia)

add_subdirectory(.. akelito)
add_subdirectory(../external/libmaelir/ports/qt libmaelir_qt)

add_library(display_properties ALIAS display_176x176)
add_library(filesystem_implementation ALIAS std_filesystem)
add_library(generated_application_state ALIAS akelito_application_state)
add_library(messages ALIAS akelito_messages)
application_state_programs(generated_application_state akelito_qt)

add_executable(akelito_qt
    accelerometer_qt.cc
    display_qt.cc
    simulator_main.cc
    simulator_mainwindow.cc
    simulator_mainwindow.ui
)

target_link_libraries(akelito_qt
    accelerometer_handler
    application_validator
    ble_connection
    ble_server_qt
    clock_handler
    demo_app
    display_properties
    etl::etl
    filesystem
    gadget_bridge
    git_version_header
    gpio_host
    hourly_histogram
    hourly_histogram_threads
    input
    job_pool_thread
    libmaelir_target
    lvgl
    navigation_handler
    nvm_host
    os_implementation
    ota_updater
    ota_updater_host
    rgb111_frame
    storage
    track_recorder
    user_interface
    vibrator_handler
    wakeup_histogram_qt
    workout_handler
    Qt6::Widgets
)

if(TARGET Qt6::Multimedia)
    target_sources(akelito_qt PRIVATE motor_sound.cc)
    target_link_libraries(akelito_qt Qt6::Multimedia)
else()
    message(STATUS "Qt Multimedia not found, the motor is silent")
    target_sources(akelito_qt PRIVATE motor_sound_none.cc)
endif()

if(APPLE)
    # macOS requires a Bluetooth usage description, also for executables without a bundle
    target_link_options(akelito_qt PRIVATE
        -Wl,-sectcreate,__TEXT,__info_plist,${CMAKE_CURRENT_SOURCE_DIR}/Info.plist
    )
    set_property(TARGET akelito_qt APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist)
    qt_import_plugins(akelito_qt INCLUDE Qt6::QDarwinBluetoothPermissionPlugin)
endif()
