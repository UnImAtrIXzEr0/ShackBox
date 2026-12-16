/* SET > DV Modes (dvmode_ui.c): a page for each digital voice mode other
 * than D-STAR, its receive filters (modes/dv_filter.h) and what its
 * receiver last heard. DMR's:
 *
 *                              DMR
 *   Colour Code  [ANY] [-] [  1  ] [+] [USE HEARD]
 *   Time Slot    [ANY] [-] [ BOTH] [+] [USE HEARD]
 *   Talk Group   [ANY] [-] [ ANY ] [+] [USE HEARD]
 *   TX Talkgroup, TX Contact, Radio ID: TX locked (bench check first)
 *   Private call filter, data, SMS: not yet
 *   Now: receiving DMR; 4 calls played, 12 held back
 *   Heard: CC 1, TS 2, 1234567 > TG 3100
 *   2311 syncs, 5130 bursts, 12 bad EMB, MSE 30
 *                                                        [ return ]
 *
 * ANY lets everything through (the receivers' way before the filters, and
 * the default); - and + step the value, and the MAIN dial steps the one
 * of the row touched last (amber; the first at the start); USE HEARD takes
 * what the receiver last heard. Each change is saved in the settings
 * (dv_*). The others have one filter row each: YSF the DG-ID, P25 the
 * NAC, NXDN the RAN, M17 the CAN. Transmit's settings are shown greyed:
 * transmitting in these modes is not to be used before its bench check. */
#ifndef DVMODE_UI_H
#define DVMODE_UI_H

#include "lvgl.h"

enum { DVMODE_DMR, DVMODE_YSF, DVMODE_P25, DVMODE_NXDN, DVMODE_M17, DVMODE_N };

struct settings;
/* the remote task, the card open: the filters as saved */
void dvmode_ui_load(const struct settings *s);

const char *dvmode_ui_name(int mode);
/* the list's value for @mode: its filters, "all calls" with none */
void dvmode_ui_summary(int mode, char *t, int size);

void dvmode_ui_build(lv_obj_t *root, int top, int mode, void (*exit)(void));
void dvmode_ui_update(void);            /* often, while it is open */
void dvmode_ui_closed(void);            /* @root deleted */
void dvmode_ui_dial(int steps);         /* the MAIN dial: the value picked */

#endif
