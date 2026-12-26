add_library(track_bitmap EXCLUDE_FROM_ALL
    track_bitmap.cc
)

target_include_directories(track_bitmap
PUBLIC
    include
)

target_link_libraries(track_bitmap
PUBLIC
    position_offset
)
