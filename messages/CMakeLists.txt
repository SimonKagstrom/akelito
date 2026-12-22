add_library(akelito_messages INTERFACE)

target_include_directories(akelito_messages
INTERFACE
    include
)

target_link_libraries(akelito_messages
INTERFACE
    base_messages
    libmaelir_interface
    post_office
)