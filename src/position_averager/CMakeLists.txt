add_library(position_averager EXCLUDE_FROM_ALL
    position_averager.cc
)

target_include_directories(position_averager
PUBLIC
    include
)

target_link_libraries(position_averager
PUBLIC
    application_state
)
