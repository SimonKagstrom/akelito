# The Zephyr compile flags (CPU, libc, Kconfig and devicetree includes) for all targets created
# below, like esp32/idf_compile_options.cmake in radbuzz
link_libraries(zephyr_interface)

# Silence the ARM "parameter passing for argument of type ... changed in GCC 7.1" notes, which
# only matter when mixing code built with GCC < 7.1
add_compile_options(-Wno-psabi)

add_subdirectory(.. akelito)
add_subdirectory(../external/libmaelir/ports/zephyr libmaelir_zephyr)
