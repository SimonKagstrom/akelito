add_library(position_offset EXCLUDE_FROM_ALL
    position_offset.cc
)

target_include_directories(position_offset
PUBLIC
    include
)

target_link_libraries(position_offset
PUBLIC
    libmaelir_interface
)
