/* The FT8 page (ft8_ui.c), MENU > FT8 (the PRESET tile's place: the stock
 * radio's presets are where its FT8 settings live). While it is open the
 * radio decodes FT8 (ft8_rx.h) and the page lists what it hears, the
 * newest first: the slot (UTC mm:ss), the SNR, the message, a CQ in green.
 * Over the list, the frequency (small) and a waterfall of the receive
 * audio, 0 to 3 kHz, where FT8's signals are short bars of tones.
 * TUNE goes to the band's FT8 frequency in USB; CLEAR empties the list. */
#ifndef FT8_UI_H
#define FT8_UI_H

#include "lvgl.h"

void ft8_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void ft8_ui_update(void);               /* often, while the page is open */
void ft8_ui_closed(void);               /* the page's @root deleted: decoding stops */

#endif
