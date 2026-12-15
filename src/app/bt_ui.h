/* The BLUETOOTH page (bt_ui.c), SET > Bluetooth Set.
 *
 *                         BLUETOOTH SET
 *   Bluetooth        [ OFF | ON ]
 *   Status           Connected: Mpow Jaws, audio on
 *   AF Output        [ AUTO | SPK | HEADSET | BOTH ]
 *   Paired (touch the headset to use)
 *     > Mpow Jaws        headset
 *       ICMultiMeter     data
 *   New devices: pair them in stock firmware for now (the module keeps
 *   the list; it shows here)                                 [ return ]
 *
 * Each kept in the settings: bt_off, bt_out (radio_audio_out), bt_addr
 * (bt_prefer). Picking a headset restarts the module, which then connects
 * it (about 10 s). */
#ifndef BT_UI_H
#define BT_UI_H

#include "lvgl.h"

void bt_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void bt_ui_update(void);                /* often, while it is open */
void bt_ui_closed(void);                /* @root deleted */

#endif
