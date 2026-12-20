generate_state_machine(navigation_state_machine navigation_state_machine.md)

add_library(navigation_handler EXCLUDE_FROM_ALL
    navigation_handler.cc
)

target_include_directories(navigation_handler
PUBLIC
    include
)

target_link_libraries(navigation_handler
PUBLIC
    application_state
    job_pool_thread
    messages
    navigation_state_machine
    post_office
)
