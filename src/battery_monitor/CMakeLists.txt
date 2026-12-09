add_library(battery_monitor EXCLUDE_FROM_ALL
    battery_monitor.cc
)

target_include_directories(battery_monitor
PUBLIC
    include
)

target_link_libraries(battery_monitor
PUBLIC
    job_pool_thread
    libmaelir_interface
    application_state
)
