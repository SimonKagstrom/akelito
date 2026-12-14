add_library(backlight_power_link EXCLUDE_FROM_ALL
    backlight_power_link.cc
)

target_include_directories(backlight_power_link
PUBLIC
    include
)

target_link_libraries(backlight_power_link
PUBLIC
    libmaelir_interface
)
