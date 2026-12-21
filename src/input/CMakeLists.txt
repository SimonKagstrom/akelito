generate_state_machine(input_state_machine input_state_machine.md)

add_library(input EXCLUDE_FROM_ALL
    input.cc
)

target_include_directories(input
PUBLIC
    include
)

target_link_libraries(input
PUBLIC
    application_state
    base_thread
    etl::etl
    input_state_machine
    messages
    post_office
)
