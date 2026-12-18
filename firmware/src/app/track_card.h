/* The GPS track logger's card side (track_card.c, docs/TRACK.md): while
 * SET > Function > GPS Logger is ON, each GPS fix offered to the library
 * (track_log.h) and the points kept written to TRKnnnn.GPX (or .CSV) in
 * \SHACKBOX\LOGS\TRACK (or, with no \SHACKBOX, \IC-705\TRACK as for the
 * other logs: sd_paths.h, SDP_TRACK), the next free number in either
 * folder.
 *
 * All of it runs in the remote task, the card's owner (track_card_poll
 * from main.c's card_poll), so the library's one-task rule holds and
 * nothing is shared but the status. The run's memory (struct track_run,
 * about 6 KB) is taken from the heap when the logger turns on and given
 * back when it turns off: nothing in .bss but this file's few words.
 *
 * Restarts: the setting is kept in SETTINGS.BIN, so after a restart the
 * logger goes on by itself in a new file once the GPS has a fix. Before
 * the first file of a run, the newest file is looked at: a GPX file a
 * power cut left without its closing tags gets them (CSV needs none).
 * Turning it off, switching the radio off and "restart" write what waits
 * and close the file. A change of Interval or Format starts a new file.
 *
 * Card wear: the text is written about once a minute (track_log.h
 * TRACK_FLUSH_MS), appended; a file past TRACK_FILE_MAX is closed and the
 * next begun. Receive only: nothing here keys or transmits. */
#ifndef TRACK_CARD_H
#define TRACK_CARD_H

#include <stdint.h>
#include "sd_paths.h"                  /* SDP_TRACK: \SHACKBOX\LOGS\TRACK, else \IC-705\TRACK */

enum {
    TRACK_OFF,                          /* the setting is OFF */
    TRACK_NO_ROOM,                      /* ON, but the heap had no room (asked again when turned on) */
    TRACK_NO_CARD,                      /* ON, no card (or not ours) */
    TRACK_GPS_OFF,                      /* ON, the GPS is switched off */
    TRACK_NO_FIX,                       /* ON, waiting for a position with the time */
    TRACK_LOGGING,                      /* ON, fixes coming */
};

struct track_status {
    int state;                          /* TRACK_* */
    int gpx;                            /* the run's format: 1 GPX, 0 CSV */
    int interval;                       /* seconds, 0 Auto */
    char name[13];                      /* the file now; "" none yet */
    uint32_t points;                    /* kept this run */
    uint32_t waiting;                   /* bytes not yet on the card */
    uint32_t lost;                      /* points (or text) not written */
    int error;                          /* the last card write's E_ code, 0 fine */
};
void track_status(struct track_status *s);     /* any task */

/* the remote task, between transfers: the setting taken up (every
 * TRACK_SETTING_MS), the newest fix offered, the text written when due */
#define TRACK_SETTING_MS 500
void track_card_poll(uint32_t now_ms);
/* switching off, "restart" (main.c app_switch_off, app_leaving): what
 * waits written and the file closed; not while the poll runs */
void track_card_flush(void);

#endif
