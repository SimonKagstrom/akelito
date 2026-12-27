set(TOP ${CMAKE_CURRENT_LIST_DIR}/../)
include(${TOP}/external/libmaelir/cmake/generate_application_state.cmake)

# The state of the watch, i.e., the libmaelir states it has. Also with those linked by libmaelir's
# modules in the programs (application_state_programs()), e.g., ota_application_state
generate_application_state(akelito_application_state
    BASE
        battery_application_state
        bluetooth_application_state
        common_application_state
        gadget_bridge_application_state
        gps_application_state
    FILES
        parameters.yml
        application_state.yml
)

target_include_directories(akelito_application_state
PUBLIC
    include
)

target_link_libraries(akelito_application_state
PUBLIC
    track_bitmap
)
