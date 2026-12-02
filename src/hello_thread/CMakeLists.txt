add_library(hello_thread EXCLUDE_FROM_ALL
    hello_thread.cc
)

target_include_directories(hello_thread
PUBLIC
    include
)

target_link_libraries(hello_thread
PUBLIC
    base_thread
    os
)
