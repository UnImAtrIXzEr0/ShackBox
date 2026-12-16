/* The Hellschreiber receive page (hell_ui.c), for MENU's DIGITAL list.
 * While it is open the radio receives Feld Hell from the receive audio
 * (hell_rx.h) and the picture runs along four lines, each column drawn twice,
 * one copy over the other (hell_strip.h), under a waterfall of 0 to 3 kHz
 * with the tone marked (red). A touch on the waterfall (snapped to the
 * signal near it) or MULTI (10 Hz a step) sets the tone. Keys: MODE (Feld
 * Hell's 7-row columns, or TALL: 14 rows), SLIP (where a column starts: a
 * pixel on, until the letters stand upright), CONTRAST (of the columns to
 * come), CLEAR, return. Receive only: transmit is locked. The picture's
 * buffer is taken from the heap the first time the page opens, and kept. */
#ifndef HELL_UI_H
#define HELL_UI_H

#include "lvgl.h"

void hell_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void hell_ui_update(void);              /* often, while the page is open */
void hell_ui_closed(void);              /* the page's @root deleted: receiving stops */
void hell_ui_dial(int steps);           /* MULTI turned: the tone */
/* before the page opens (a mode label touched, autoid.h): the tone on @hz
 * (kept in range, on a 10 Hz step) */
void hell_ui_tune(int hz);
int hell_ui_tone(void);                 /* the tone now */

#endif
