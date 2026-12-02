/**
 * @file lv_conf.h
 * LVGL configuration. Only settings which differ from the LVGL defaults are
 * listed here, see lv_conf_template.h in LVGL for the full set of options.
 *
 * Not used yet, but required by the LVGL CMake configuration.
 */

#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_USE_STDLIB_MALLOC    LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING    LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF   LV_STDLIB_CLIB

#endif /* LV_CONF_H */
