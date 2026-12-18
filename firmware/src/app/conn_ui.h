/* The CONNECTORS page (conn_ui.c), SET > Connectors: what the radio's
 * sockets do in this firmware, live.
 *
 *                           CONNECTORS
 *   USB Port          Serial console (CDC-ACM)
 *   USB Status        port open
 *   USB Traffic       in 1234 B, out 56.7 kB
 *   AF Output         Speaker (AUTO)
 *                     choose it in SET > Bluetooth Set
 *   CI-V              OFF (SET > Function > CI-V USB)
 *   USB Audio/MOD     OFF (SET > Function > USB Audio)
 *   Phones Level      not yet
 *   External Keypad   not yet
 *                                               [ return ]
 *
 * USB: drivers/usb.h's state and counters. AF Output: where the DSP was
 * last told to send the receive audio (radio_audio_route) and the
 * setting it comes from (radio_audio_out, SET > Bluetooth Set). Nothing
 * here is changed: the console is how the radio is reached on the bench. */
#ifndef CONN_UI_H
#define CONN_UI_H

#include "lvgl.h"

void conn_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void conn_ui_update(void);              /* often, while it is open */
void conn_ui_closed(void);              /* @root deleted */

#endif
