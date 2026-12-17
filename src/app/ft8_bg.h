/* FT8 in background (SET > Function, settings.ft8_bg): FT8 / FT4 decoded
 * with the FT8 page closed, so the band scope keeps labelling what is
 * heard (ft8_marks). Worked out here without the RTOS (ft8_bg.c), for the
 * host tests; the ft8 task (ft8_rx.c) asks it every round.
 *
 * It runs only with the setting ON, the page closed (open, the page runs
 * the receiver itself, as before), the radio in USB on one of TUNE's dial
 * frequencies (ft8_is_dial: FT8's, else FT4's, which says the mode), the
 * squelch not shut, and the receivers' shared work area (shackbox_rxmode.h)
 * left to it: while another of its users (WSPR's page) is turned on or
 * holds it, background decoding lets it go and waits. The mode detector
 * (the scope's mode labels, autoid_rx.h) gives the area way to it. Receive only:
 * nothing is sent, and the contact's sequencer (ft8_tx.h) is not told of
 * what it hears. */
#ifndef FT8_BG_H
#define FT8_BG_H

#include <stdint.h>

enum ft8_bg_mode { FT8_BG_OFF, FT8_BG_FT8, FT8_BG_FT4 };

struct ft8_bg_in {
    int setting;                        /* settings.ft8_bg: ON */
    int page;                           /* the FT8 page open (it runs the receiver) */
    int usb;                            /* the radio in USB */
    uint32_t dial_hz;                   /* its dial: the one asked for, else the radio's */
    int sql_shut;                       /* the squelch closed for a while (ft8_bg_sql) */
    int other_on;                       /* another user of the work area turned on (WSPR) */
    int owner;                          /* the area's holder, SBX_RXMODE_* */
};

/* what background decoding should run now: enum ft8_bg_mode */
int ft8_bg_mode(const struct ft8_bg_in *in);

/* what the ft8 task runs, from the page's asking (@page on, @page_ft4 its
 * FT4 key) and background decoding's @bg (enum ft8_bg_mode): 1 on, its
 * mode into *@ft4 (1 FT4); 0 off (*@ft4 then the page's) */
int ft8_bg_want(int page, int page_ft4, int bg, int *ft4);

/* The same with Scout (scout_run.h) asking too (@scout): the page first
 * (opening it stops Scout, so both only for a moment), then Scout, always
 * FT8 (*@ft4 0), then background decoding's @bg. Background decoding is
 * off while Scout runs: ft8_bg_mode's @page is then given as 1. */
int ft8_bg_want_scout(int page, int page_ft4, int scout, int bg, int *ft4);

/* The squelch "shut" only once closed FT8_BG_SQL_MS on end: a signal
 * opening it now and then (SQL above 0) does not start and stop the
 * receiver each time. SQL 0 keeps it open. */
#define FT8_BG_SQL_MS 3000

struct ft8_bg_sql {
    int closed;                         /* closed when last asked */
    uint32_t since_ms;                  /* ... from then */
};

/* @open the squelch now, at @now_ms (any clock in ms, wrapping): 1 shut */
int ft8_bg_sql(struct ft8_bg_sql *s, int open, uint32_t now_ms);

#endif
