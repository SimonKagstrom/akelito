# The Zephyr compile flags (CPU, libc, Kconfig and devicetree includes) for all targets created
# below, like esp32/idf_compile_options.cmake in radbuzz
link_libraries(zephyr_interface)

add_subdirectory(.. akelito)
add_subdirectory(../external/libmaelir/ports/zephyr libmaelir_zephyr)
