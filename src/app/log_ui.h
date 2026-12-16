/* SET > QSO/RX Log (log_ui.c): the RX HISTORY's settings (call_log.h,
 * call_ui.h) on a page: how many calls it holds and where, the CALL
 * display (OFF / LINE / CARD, the setting the QUICK MENU's Call Display
 * changes), VIEW (the history, call_ui.c) and CLEAR LOG on a second press
 * within 3 s. Every digital voice call received is kept: there is no
 * setting to stop it, and no QSO log of our own contacts yet. */
#ifndef LOG_UI_H
#define LOG_UI_H

#include "lvgl.h"

/* the page under @root's title bar (@top high); @exit on its return key,
 * @view on VIEW (the menu closed, the history opened) */
void log_ui_build(lv_obj_t *root, int top, void (*exit)(void), void (*view)(void));
void log_ui_update(void);
void log_ui_closed(void);

#endif
