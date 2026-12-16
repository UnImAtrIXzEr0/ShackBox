/* The DTMF page (dtmf_ui.c), MENU page 2 > DTMF: the DTMF memory (dtmf.h)
 * and its speed.
 *
 *                               DTMF
 *   [ 1  123*#        ] [ 9               ]   [ EDIT  ]
 *   [ 2               ] [ 10  A0B1        ]   [ SPEED ]
 *   ...  (16 channels, a touch picks one)     [ SEND  ]  greyed
 *   SEND: TX locked (bench check first)
 *   No DTMF decoder for receive                [return]
 *
 * EDIT opens a keypad over the channels: 0-9, A-D, * and #, DEL, CLEAR,
 * OK (kept, to the card) and CANCEL; EXIT closes it first. SPEED (100,
 * 200, 300, 500 ms a digit) is kept in the settings (dtmf_speed) for when
 * sending is checked; nothing is sent. */
#ifndef DTMF_UI_H
#define DTMF_UI_H

#include "lvgl.h"

void dtmf_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void dtmf_ui_update(void);              /* often, while it is open */
void dtmf_ui_closed(void);              /* @root deleted */
int dtmf_ui_back(void);                 /* EXIT: 1 if the keypad was open (closed now) */

#endif
