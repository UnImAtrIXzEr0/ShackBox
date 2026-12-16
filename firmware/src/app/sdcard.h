/* SET > SD Card's work on the card (sdcard.c). The remote task owns the
 * card, so the page asks (sdcard_ask, any task) and that task does it in
 * its turn (sdcard_poll, main.c card_poll); the page reads what came of
 * it (sdcard_get).
 *
 *   SD_LOOK   the card's state, the volume's size, Open705's files in
 *             \IC-705 and their sizes; then the free space, counted a few
 *             FAT sectors a turn
 *   SD_SAVE   settings_copy_save(): the settings into SETBAK.BIN
 *   SD_LOAD   settings_copy_load(): SETBAK.BIN back, used at the next start
 *   SD_SPEED  1 MB written to free clusters (fat_stream_add, which reads
 *             each part back), read again and checked, then given back
 *             (fat_stream_cancel): never a file, nothing else touched
 *
 * Nothing formats the card or deletes or writes any file but SETBAK.BIN. */
#ifndef SDCARD_H
#define SDCARD_H

#include <stdint.h>
#include "sd_text.h"

enum { SD_NONE, SD_LOOK, SD_SAVE, SD_LOAD, SD_SPEED };

#define SD_SPEED_KB 1024

struct sdcard_view {
    unsigned seq;                       /* moves on with each change */
    int looked;                         /* SD_LOOK done at least once */
    int open;                           /* \IC-705 open (card_open) */
    int present;                        /* the slot's card-detect */
    char info[40];                      /* card_info: "SDHC, FAT32", or what is wrong */
    uint32_t kb, cluster_bytes;         /* the volume's size; one cluster */
    uint32_t free_kb;                   /* free so far */
    int counted;                        /* % of the FAT counted; 100: done */
    int count_error;                    /* 0, or the E_ code that stopped it */
    struct {
        uint32_t size;
        int found;
    } files[SD_FILES];                  /* as sd_files[] */
    int busy;                           /* SD_*: asked or under way; SD_NONE: idle */
    int done, result;                   /* the last job done, and its 0 or E_ code */
    uint32_t write_ms, read_ms;         /* SD_SPEED: SD_SPEED_KB each way */
    int held;                           /* settings_held() */
};

void sdcard_ask(int job);               /* any task; a job asked while one waits replaces it */
void sdcard_get(struct sdcard_view *v); /* any task */
void sdcard_poll(void);                 /* the remote task */

#endif
