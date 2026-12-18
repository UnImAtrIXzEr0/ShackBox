/* The GPS track logger's logic (track_log.c, docs/TRACK.md): the settings'
 * values, a GPS fix as the library takes it, and the text on its way to
 * the card. The card's side is track_card.h; which fixes are kept and
 * their text (GPX 1.1 or CSV) is the library's (shackbox_track.h).
 *
 * SET > Function > GPS Logger ON keeps the radio's track: at Interval
 * Auto a point when the radio moved 25 m, turned 20 degrees while moving,
 * or every 5 minutes while parked (GPS jitter is not logged); at 1, 5,
 * 10, 30 or 60 s a point that often while there is a fix. A gap of more
 * than 10 minutes starts a new GPX segment.
 *
 * The text is kept in RAM (struct track_run, in the heap only while the
 * logger is ON) and written in one go every TRACK_FLUSH_MS, or sooner
 * when TRACK_FLUSH_AT bytes wait, so the card is written about once a
 * minute, not at every point. A power cut loses at most that minute.
 *
 * Receive only: nothing here keys or transmits. No floats. */
#ifndef TRACK_LOG_H
#define TRACK_LOG_H

#include <stdint.h>

/* ---- the settings (settings.h track_on, track_iv, track_fmt) ---- */
#define TRACK_INTERVALS { 0, 1, 5, 10, 30, 60 }     /* track_iv 0..5: seconds, 0 Auto */
int track_on_of(int setting);           /* 1 only for exactly 1 */
int track_interval_of(int setting);     /* the seconds, 0 Auto (any other value: Auto) */
int track_next_interval(int setting);   /* a touch on the row: Auto, 1, 5, 10, 30, 60 s, Auto */
int track_gpx_of(int setting);          /* 1 GPX (the default), 0 CSV (exactly 1) */

/* UTC seconds since 1970 for a GPS date and time; 0 if out of range
 * (before 2020 or from 2100 on, or a field off) */
uint32_t track_unix(int year, int month, int day, int hh, int mm, int ss);

/* a fix as the library takes it */
struct track_fix {
    uint32_t t;                         /* UTC seconds since 1970 */
    int32_t lat_e7, lon_e7;             /* 1e-7 degree */
    int has_alt;
    int32_t alt_dm;
    uint32_t speed_cms;
    int course_cdeg;                    /* -1 unknown */
};

/* what the GPS gives (a copy of gps.h's fields): 1 and *@f if it is a
 * position with a good time */
struct track_gps {
    int on, fix, time_ok, fix_type;
    int32_t lat_e6, lon_e6, alt_dm;
    uint32_t speed_cms;
    int course_cdeg;
    int year, month, day, hh, mm, ss;
};
int track_fix_of(const struct track_gps *g, struct track_fix *f);

/* ---- the text on its way to the card ---- */
#define TRACK_BUF      6144             /* the text waiting */
#define TRACK_FLUSH_AT 4096             /* written when this much waits ... */
#define TRACK_FLUSH_MS 60000            /* ... or the oldest is this old */
#define TRACK_TAIL     64               /* kept free for a file's closing tags */
#define TRACK_FILE_MAX (1024u * 1024u)  /* a file this long: closed, the next one begun */

struct track_run {
    int gpx;                            /* 1 GPX, 0 CSV */
    int interval;                       /* seconds, 0 Auto */
    uint32_t last_t;                    /* the last fix offered; 0 none */
    uint32_t file_bytes;                /* in the file now, written and waiting */
    uint32_t points;                    /* kept in this run */
    uint32_t lost;                      /* kept, but no room for the text */
    uint32_t first_ms;                  /* when the oldest waiting text came */
    uint16_t len;                       /* the text waiting */
    uint16_t split;                     /* a new file from byte split - 1; 0 none */
    uint8_t head;                       /* the next text starts a file: its head first */
    char buf[TRACK_BUF];
};

/* a new run: the library's choice of fixes set for @interval (0 Auto),
 * nothing waiting, the next text starting a file */
void track_run_start(struct track_run *r, int gpx, int interval);
/* a fix: 1 if its text was added (a file's head first when one starts;
 * a file past TRACK_FILE_MAX closed and the next begun, at r->split) */
int track_run_fix(struct track_run *r, const struct track_fix *f, uint32_t now_ms);
/* the run ends: a GPX file's closing tags added (none for CSV, nor when
 * no file was begun). 0, or -1 if they did not fit (not expected) */
int track_run_end(struct track_run *r);
/* 1 if the text waiting should go to the card now */
int track_run_due(const struct track_run *r, uint32_t now_ms);
/* the text written (or dropped): nothing waits */
void track_run_written(struct track_run *r);

#endif
