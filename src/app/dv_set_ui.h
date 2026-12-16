/* The DV SET page (dv_set_ui.c), SET > DV Set: D-STAR receive settings
 * that have something behind them, the rest greyed with the reason.
 *
 *                              DV SET
 *   Digital SQL     [ OFF ] [ CSQL ] [ CODE ]        CODE: not yet
 *   MY call         N0CALL (SET > My Station)
 *   RX History      [ ALL ] [ LATEST ]   one line a caller
 *   Received        headers 12, last flags 00  BK 0  EMR 0  kept quiet 1
 *   Standby Beep    not yet (no beep sound)
 *   RX>CS Speed     not yet
 *   DV Auto Detect  not yet
 *   DV Fast Data    not yet
 *   BK, EMR, DV Data TX, TX Call Sign: TX locked (bench check first)  [return]
 *
 * CSQL (app/dv_set.h): a call is played only when its UR is our call, or
 * it carries BK or EMR. RX History LATEST: the RX HISTORY keeps a
 * caller's newest call only. Both kept in the settings (dv_dsql,
 * dv_rx_latest). */
#ifndef DV_SET_UI_H
#define DV_SET_UI_H

#include "lvgl.h"
#include "settings.h"

void dv_set_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void dv_set_ui_update(void);            /* often, while it is open */
void dv_set_ui_closed(void);            /* @root deleted */

/* the GUI task, every second: the settings @s to the D-STAR receiver */
void dv_set_ui_apply(const struct settings *s);

/* our call as SET > My Station keeps it (settings.ft8_call) into @out
 * (@size bytes); "" when none */
void dv_set_ui_my(const struct settings *s, char *out, int size);

#endif
