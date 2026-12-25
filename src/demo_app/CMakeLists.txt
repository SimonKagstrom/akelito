add_library(demo_app EXCLUDE_FROM_ALL
    demo_app.cc
)

target_include_directories(demo_app
PUBLIC
    include
)

target_link_libraries(demo_app
PUBLIC
    application_state
    job_pool_thread
    messages
    post_office
PRIVATE
    position_offset
)
