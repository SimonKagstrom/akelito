generate_state_machine(vibration_handler_state_machine vibration_handler_state_machine.md)

add_library(vibrator_handler EXCLUDE_FROM_ALL
    vibrator_handler.cc
    vibration.cc
)

target_include_directories(vibrator_handler
PUBLIC
    include
)

target_link_libraries(vibrator_handler
PUBLIC
    job_pool_thread
    application_state
    messages
    post_office
    vibration_handler_state_machine
)
