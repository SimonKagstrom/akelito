generate_state_machine(track_recorder_state_machine track_recorder_state_machine.md)

add_library(track_recorder EXCLUDE_FROM_ALL
    track_recorder.cc
)

target_include_directories(track_recorder
PUBLIC
    include
)

target_link_libraries(track_recorder
PUBLIC
    application_state
    base_thread
    filesystem
    position_averager
    track_file
    track_recorder_state_machine
)
