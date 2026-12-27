generate_state_machine(night_mode_handler_state_machine night_mode_handler_state_machine.md)

add_library(night_mode_handler EXCLUDE_FROM_ALL
    night_mode_handler.cc
)

target_include_directories(night_mode_handler
PUBLIC
    include
)

target_link_libraries(night_mode_handler
PUBLIC
    application_state
    job_pool_thread
    night_mode_handler_state_machine
PRIVATE
    ota_application_state
)
