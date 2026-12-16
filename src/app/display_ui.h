/* The DISPLAY page (display_ui.c), SET > Display, and the gui task's
 * part of its settings (display.h).
 *
 *                            DISPLAY
 *   LCD Backlight     [ AUTO ] [ - ]  50%  [ + ]
 *   Screen Saver      [ OFF | 15min | 30min | 60min ]
 *   Display Type      not yet
 *   Meter Peak Hold   not yet
 *   Opening Message   not yet
 *   Now: 38%, light sensor 312
 *                                               [ return ]
 *
 * AUTO is the stock firmware's automatic backlight (lcd_auto_backlight);
 * - and + leave it for a fixed level, 10 % a step. The screen saver turns
 * the backlight off after that long with no key, dial or touch, never
 * while transmitting; the first input after only lights it again. Both
 * kept in the settings (lcd_light, saver_min). */
#ifndef DISPLAY_UI_H
#define DISPLAY_UI_H

#include "lvgl.h"
#include "input.h"

void display_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void display_ui_update(void);           /* often, while it is open */
void display_ui_closed(void);           /* @root deleted */

/* the gui task: every 0.1 s, the backlight as the settings say */
void display_ui_tick(void);
/* the gui task: every input first; 1 when it only woke the screen (drop it) */
int display_ui_input(const struct input_event *e);

#endif
