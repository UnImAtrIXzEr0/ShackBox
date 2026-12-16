/* WORLD.MAP from the card for the world map page (world_file.c): the GUI
 * task wants it while the page is open (world_file_want), the remote task,
 * the card's owner, reads it at its next turn (world_file_poll) into a
 * buffer from the heap (WMAP_BYTES, 32,400 bytes, and the file itself,
 * about 6 KB, only while it is read), and gives the buffer back once the
 * page no longer wants it. Read only: the file is never written. */
#ifndef WORLD_FILE_H
#define WORLD_FILE_H

#include <stdint.h>
#include "world_map.h"

enum {
    WF_NONE,                            /* not wanted */
    WF_READING,                         /* wanted; the remote task's turn */
    WF_OK,                              /* read: world_file_px() */
    WF_NOFILE,                          /* no WORLD.MAP in \IC-705 */
    WF_BAD,                             /* refused: world_file_note() says why */
    WF_NOCARD,                          /* no card, or no \IC-705 */
    WF_NOMEM,                           /* not the room in the heap */
};

/* the GUI task */
void world_file_want(int on);
int world_file_state(void);
/* WF_OK: the pixels (world_map.h's layout) and colours, until
 * world_file_want(0) */
const uint8_t *world_file_px(void);
const struct wmap_info *world_file_info(void);
/* what the state means, for the page: "WORLD map file missing", ... */
const char *world_file_note(void);

/* the remote task */
void world_file_poll(void);

#endif
