add_library(vibrator_handler EXCLUDE_FROM_ALL
    vibrator_handler.cc
)

target_include_directories(vibrator_handler
PUBLIC
    include
)

target_link_libraries(vibrator_handler
PUBLIC
    job_pool_thread
    libmaelir_interface
    messages
    post_office
)
