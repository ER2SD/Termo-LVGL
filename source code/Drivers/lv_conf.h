/*
 * LVGL configuration for STM32L152RC + 2.8" ILI9341 (240x320, SPI)
 * The MCU has only 32KB SRAM, so memory is sized carefully:
 *   - LV heap (objects + draw buffers) : 16 KB
 *   - Display flush buffer (240x16 px) :  7.5 KB (in main.c)
 */
#ifndef LV_CONF_H
#define LV_CONF_H

/* Display: RGB565 matches the ILI9341 16-bit pixel format */
#define LV_COLOR_FORMAT_DEFAULT   LV_COLOR_FORMAT_RGB565
#define LV_DPI_DEF                130

/* Memory: use LVGL's built-in allocator (no malloc from the tiny 1KB heap) */
#define LV_USE_STDLIB_MALLOC      LV_STDLIB_BUILTIN
#define LV_MEM_SIZE               (16 * 1024)

/* No RTOS, plain superloop */
#define LV_USE_OS                 LV_OS_NONE

/* Tick source: HAL_GetTick() (SysTick, 1 ms) - no manual lv_tick_inc() needed */
#define LV_TICK_CUSTOM            1
#define LV_TICK_CUSTOM_INCLUDE    "main.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (HAL_GetTick())

/* Keep the code small: no logging, no debug features */
#define LV_USE_LOG                0
#define LV_USE_REFR_DEBUG         0
#define LV_USE_ASSERT_NULL        0
#define LV_USE_ASSERT_STYLE       0
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ         0

/* Software rendering (CPU draw), single draw unit */
#define LV_USE_DRAW_SW            1
#define LV_DRAW_SW_DRAW_UNIT_CNT  1

/* Fonts: 14 (default) + 16/24/28 for the demo labels */
#define LV_FONT_MONTSERRAT_14     1
#define LV_FONT_MONTSERRAT_16     1
#define LV_FONT_MONTSERRAT_24     1
#define LV_FONT_MONTSERRAT_28     1

/* Theme */
#define LV_USE_THEME_DEFAULT      1

/* Disable widgets the demo does not use to save flash (256KB total) */
#define LV_USE_KEYBOARD           0
#define LV_USE_TEXTAREA           0
#define LV_USE_SPINBOX            0
#define LV_USE_MSGBOX             0
#define LV_USE_TABLE              0
#define LV_USE_CALENDAR           0
#define LV_USE_TABVIEW            0
#define LV_USE_TILEVIEW           0
#define LV_USE_LIST               0
#define LV_USE_BTNMATRIX        0
#define LV_USE_CANVAS             0
#define LV_USE_SPAN               0
#define LV_USE_SCALE              0
#define LV_USE_IMGBTN           0
#define LV_USE_LINE               0
#define LV_USE_ARCLABEL           0

#endif /* LV_CONF_H */
