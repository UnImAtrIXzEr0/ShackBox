/* The SD CARD page (sdcard_ui.c), SET > SD Card: what is on the card, read
 * back by the remote task (sdcard.h).
 *
 *                            SD CARD
 *   Card      SDHC, FAT32           \IC-705
 *   Volume    29.72 GB              BOOT.BIN          52 KB
 *   Free      29.70 GB (99%)        APP.BIN          1.9 MB
 *   Cluster   32 KB                 DSPPROG.BIN       ...
 *   Write     1.20 MB/s             ...
 *   Read      4.80 MB/s             SETBAK.BIN  (this page's own)
 *   the last action's outcome
 *  [Refresh][Save copy][Load copy][Speed test]             [ return ]
 *
 * Save copy: the settings into \IC-705\SETBAK.BIN. Load copy (touched
 * twice): SETBAK.BIN becomes the settings, used from the next start.
 * Speed test: 1 MB to free clusters and back, never a file (Write counts
 * fat.c reading each part back as it writes, so it is the slower).
 * Nothing here formats the card or deletes or writes another file. */
#ifndef SDCARD_UI_H
#define SDCARD_UI_H

#include "lvgl.h"

void sdcard_ui_build(lv_obj_t *root, int top, void (*exit)(void));
void sdcard_ui_update(void);            /* often, while it is open */
void sdcard_ui_closed(void);            /* @root deleted */

#endif
