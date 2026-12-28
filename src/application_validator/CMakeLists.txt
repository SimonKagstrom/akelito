add_library(application_validator EXCLUDE_FROM_ALL
    application_validator.cc
)

target_include_directories(application_validator
PUBLIC
    include
)

target_link_libraries(application_validator
PUBLIC
    application_state
    job_pool_thread
    messages
    post_office
PRIVATE
    bluetooth_application_state
)
