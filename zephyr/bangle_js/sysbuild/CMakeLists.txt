cmake_minimum_required(VERSION 3.28)

# The board definitions (zephyr/boards/<vendor>/<board>), for all images
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_LIST_DIR}/../..)

find_package(Sysbuild REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(sysbuild LANGUAGES)
