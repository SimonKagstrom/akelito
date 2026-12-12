generate_state_machine(accelerometer_handler_state_machine accelerometer_handler_state_machine.md)

add_library(accelerometer_handler EXCLUDE_FROM_ALL
    accelerometer_handler.cc
)

target_include_directories(accelerometer_handler
PUBLIC
    include
)

target_link_libraries(accelerometer_handler
PUBLIC
    accelerometer_handler_state_machine
    application_state
    post_office
    messages
    job_pool_thread
)
