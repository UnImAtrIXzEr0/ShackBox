/* The WSPR page (wspr_ui.c), receive only, for the DIGITAL launcher. While
 * it is open the radio listens to WSPR's two-minute slots (wspr_rx.h) and
 * lists the spots, the newest first: UTC, SNR, the audio Hz of the
 * signal's centre, the call, grid and power, and the distance and bearing
 * from our grid (the GPS's, else the FT8 grid setting). A call heard in
 * one slot only is grey (WSPR has no CRC: it may be a false decode); heard
 * again in a later slot, cyan. Over the list, the frequency (on the
 * title's line) and a waterfall of the audio, 0 to 3 kHz, WSPR's 200 Hz
 * marked green under it. MULTI turned (or a touch) picks a spot: the line
 * under the list gives its RF frequency, time offset and how many slots
 * heard it. TUNE goes to the band's WSPR dial frequency in USB.
 *
 * MARS shows MarsChat instead of the spots (WSPR goes back): the text
 * messages put together from the same slots (wspr_rx.h), the newest
 * first: UTC of the newest frame, SNR, Hz, the station (#n: frames carry
 * no callsign, so a station is a frequency and a half of the slots) and
 * the text; amber while more is to come, dim with frames lost ("_____"),
 * violet for control frames. Picked, the text scrolls to show all of it
 * and the line under the list gives the station, frames and losses.
 * Punctuation and phrases show as {38} and {P2}: not decoded yet.
 *
 * No drift column: shackbox-modes' receiver does not measure drift. */
#ifndef WSPR_UI_H
#define WSPR_UI_H

#include "lvgl.h"

void wspr_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void wspr_ui_update(void);              /* often, while the page is open */
void wspr_ui_closed(void);              /* the page's @root deleted: decoding stops */
void wspr_ui_dial(int steps);           /* MULTI turned: the spot picked */

#endif
