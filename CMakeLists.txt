# The common parts for all targets, added from e.g. nordic/ or qt/

# The common lv_conf.h for all platforms. A cache variable, since LVGL is added from libmaelir
# (not below this directory), and LVGL declares it as a cache variable itself
set(LV_BUILD_CONF_DIR ${CMAKE_CURRENT_SOURCE_DIR}/lvgl_config CACHE PATH "Directory with lv_conf.h" FORCE)

add_subdirectory(src)
