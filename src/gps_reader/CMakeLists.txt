add_library(gps_reader EXCLUDE_FROM_ALL
    casic.cc
    gps_reader.cc
)

target_include_directories(gps_reader
PUBLIC
    include
)

target_link_libraries(gps_reader
PUBLIC
    application_state
    job_pool_thread
    libmaelir_interface
    nmea_parser
)
