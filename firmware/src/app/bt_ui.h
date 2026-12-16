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
 * it (about 10 s); with Bluetooth OFF it is kept for the next ON. Three
 * devices show at a time: more (the module keeps up to BT_DEVS), the MAIN
 * dial scrolls them, and the list's title says so. A touch on the
 * pairing line says why there is no pairing here: the module's pairing
 * commands are not known yet. */
#ifndef BT_UI_H
#define BT_UI_H

#include "lvgl.h"

void bt_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void bt_ui_update(void);                /* often, while it is open */
void bt_ui_dial(int steps);             /* the MAIN dial: the paired list scrolled */
void bt_ui_closed(void);                /* @root deleted */

#endif
