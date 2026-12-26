set(TOP ${CMAKE_CURRENT_LIST_DIR}/../)
include(${TOP}/external/libmaelir/cmake/generate_application_state.cmake)

generate_application_state(akelito_application_state
    BASE
        libmaelir_application_state
        libmaelir_gadget_bridge_application_state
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
