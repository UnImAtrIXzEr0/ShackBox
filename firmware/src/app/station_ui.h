/* SET > My Station (station_ui.c): our callsign ("My Call", as stock
 * calls it) and grid square, the ones FT8 transmit sends (settings
 * ft8_call, ft8_grid; the console's "ft8 call" / "ft8 grid" set the
 * same). EDIT opens a keyboard of capitals, digits and '/'; what is typed
 * is checked as the console's (station.h) and saved, or refused with a
 * note saying why. The GPS's grid shows beside the saved one, with "Use
 * GPS grid" to save its square. */
#ifndef STATION_UI_H
#define STATION_UI_H

#include "lvgl.h"

/* the page under @root's title bar (@top high); @exit on its return key */
void station_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void station_ui_update(void);
void station_ui_closed(void);
/* EXIT: the keyboard closed, 1; 0 if none was open */
int station_ui_back(void);

#endif
