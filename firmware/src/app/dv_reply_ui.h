/* The DV AUTO REPLY page (dv_reply_ui.c), MENU page 2 > DV A-RPLY.
 *
 *                          DV AUTO REPLY
 *   Auto Reply  [ OFF ] [ ON ] [ VOICE ] [ POSITION ]
 *   TX locked (bench check first): kept, nothing is sent
 *   Calls to N0CALL in the RX HISTORY: 2
 *     W1AW    /705   via W1AW  B    145.250   12 min ago
 *     ...
 *                                                         [return]
 *
 * Stock answers a call addressed to our call (its UR is MY) by sending
 * our call, a recorded voice or our position. A reply transmits, so the
 * choice is only kept (settings.dv_reply). What is useful now: the calls
 * that would have been answered, from the RX HISTORY (dv_reply_due), so
 * the operator sees who called. */
#ifndef DV_REPLY_UI_H
#define DV_REPLY_UI_H

#include "lvgl.h"

void dv_reply_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void dv_reply_ui_update(void);          /* often, while it is open */
void dv_reply_ui_closed(void);          /* @root deleted */

#endif
