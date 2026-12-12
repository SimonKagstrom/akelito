generate_state_machine(accelerometer_handler_state_machine accelerometer_handler_state_machine.md)

# MPL 2.0, see espruino_stepcount/README.md
add_library(espruino_stepcount EXCLUDE_FROM_ALL
    espruino_stepcount/int_sqrt32.c
    espruino_stepcount/stepcount.c
)

target_include_directories(espruino_stepcount
PUBLIC
    espruino_stepcount
)

add_library(accelerometer_handler EXCLUDE_FROM_ALL
    accelerometer_handler.cc
)

target_include_directories(accelerometer_handler
PUBLIC
    include
)

target_link_libraries(accelerometer_handler
PRIVATE
    espruino_stepcount
PUBLIC
    accelerometer_handler_state_machine
    application_state
    post_office
    messages
    job_pool_thread
)
