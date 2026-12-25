generate_state_machine(workout_handler_state_machine workout_handler_state_machine.md)

add_library(workout_handler EXCLUDE_FROM_ALL
    workout_handler.cc
)

target_include_directories(workout_handler
PUBLIC
    include
)

target_link_libraries(workout_handler
PUBLIC
    application_state
    job_pool_thread
    workout_handler_state_machine
PRIVATE
    position_offset
)
