/* The FT8 page (ft8_ui.c), MENU > FT8 (the PRESET tile's place: the stock
 * radio's presets are where its FT8 settings live). While it is open the
 * radio decodes FT8 (ft8_rx.h) and the page lists what it hears, the
 * newest first: the slot (UTC mm:ss), the SNR, the message, a CQ in green.
 * Over the list, the frequency (small) and a waterfall of the receive
 * audio, 0 to 3 kHz, where FT8's signals are short bars of tones.
 * The frequency rides on the title's line. Each decode: the time, SNR,
 * who sent it (left, green for a CQ) and the message (right). MULTI turned
 * (or a touch) picks a decode, highlighted; MULTI pushed (or REPLY, or a
 * second touch) answers it. CQ calls, STOP ends a contact. A tap on the
 * waterfall picks the decode at that audio frequency; held, it hides the
 * waterfall (a row more; a tap on the bar left shows it); a tap on its
 * kHz scale sets the TX offset (the red mark). Transmit is ft8_tx.h's:
 * locked until the bench check. TUNE goes to the band's FT8 frequency.
 * The key under RETURN switches between FT8 and FT4 (7.5 s cycles,
 * receive only: CQ and REPLY refuse; TUNE goes to the band's FT4
 * frequency); the title line shows FT4 while it is on. */
#ifndef FT8_UI_H
#define FT8_UI_H

#include "lvgl.h"

void ft8_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void ft8_ui_update(void);               /* often, while the page is open */
void ft8_ui_closed(void);               /* the page's @root deleted: decoding (and TX) stops */
void ft8_ui_dial(int steps);            /* MULTI turned: the decode picked */
void ft8_ui_push(void);                 /* MULTI pushed: answer it */

#endif
