/* The screen simulator's LVGL configuration: the radio's (gui/lv_conf.h),
 * with twice its heap, as LVGL's objects are about half as big again with
 * the PC's 8-byte pointers: the pages the radio has room for, the
 * simulator has too. (When the radio runs out is not simulated.) */
#ifndef SIM_LV_CONF_H
#define SIM_LV_CONF_H

#include "../../gui/lv_conf.h"

#undef LV_MEM_SIZE
#define LV_MEM_SIZE (2 * 256 * 1024)

#endif
