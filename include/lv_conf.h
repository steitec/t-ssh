// Minimal LVGL 9.2 configuration for T-Boot. Everything not set here uses the
// defaults from lv_conf_internal.h.
#if 1
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16

// Use the C library: on the ESP32-S3 with PSRAM, larger allocations go to PSRAM.
#define LV_USE_STDLIB_MALLOC   LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING   LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF  LV_STDLIB_CLIB

#define LV_USE_OS              LV_OS_NONE
#define LV_DEF_REFR_PERIOD     20
#define LV_DPI_DEF             130

#define LV_USE_LOG             0
#define LV_USE_ASSERT_NULL     1
#define LV_USE_ASSERT_MALLOC   1

#define LV_FONT_MONTSERRAT_12  1
#define LV_FONT_MONTSERRAT_14  1
#define LV_FONT_MONTSERRAT_16  1
#define LV_FONT_MONTSERRAT_20  1
#define LV_FONT_MONTSERRAT_28  1
#define LV_FONT_DEFAULT        &lv_font_montserrat_14

#define LV_USE_THEME_DEFAULT   1
#define LV_USE_SNAPSHOT        1   // serial screenshots (ui/DebugConsole)
#define LV_THEME_DEFAULT_GROW  0
#define LV_THEME_DEFAULT_TRANSITION_TIME 60

// Unused heavy widgets
#define LV_USE_CALENDAR  0
#define LV_USE_CHART     0
#define LV_USE_SPAN      0
#define LV_USE_TILEVIEW  0
#define LV_USE_WIN       0
#define LV_USE_MENU      0
#define LV_USE_SCALE     0
#define LV_USE_ARCLABEL  0

#endif
#endif
