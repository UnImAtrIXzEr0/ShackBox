/* APRS receive's arithmetic (aprs_view.c), apart from the RTOS and the
 * radio for the host tests: the 16 kHz receive audio to the modem's
 * 24 kHz, the digipeater path of each station's last frame (from its
 * TNC2 text), the age and bearing as the page shows them, and the
 * radar's scales. */
#ifndef APRS_VIEW_H
#define APRS_VIEW_H

#include <stdint.h>

/* ---- 16 kHz to 24 kHz: up by 3, a 48-tap low-pass at 48 kHz (6.5 kHz,
 * Blackman), down by 2; 3 samples out for every 2 in, unity gain ---- */
#define APRS_UP_TAPS 16                 /* a phase's taps */

struct aprs_up {
    int16_t h[APRS_UP_TAPS];            /* the input, newest first */
    uint8_t odd;                        /* the next input's number is odd */
};

void aprs_up_init(struct aprs_up *u);
/* @n samples in; the samples out (at most (3 n + 1) / 2) to @out */
int aprs_up_run(struct aprs_up *u, const int16_t *in, int n, int16_t *out);

/* ---- the path a station was last heard by, and when ---- */
#define APRS_CALL  10                   /* "W1BAW-15" and its 0 */
#define APRS_PATH  48                   /* "WIDE1-1,N1ABC-3*,WIDE2*" and its 0 */
#define APRS_PATHS 64                   /* stations kept; the one heard longest ago makes room */

/* TNC2 text "SRC>DEST,DIGI1,DIGI2*:info" (@len bytes, no 0 needed): the
 * sender to @src and the digipeaters (after DEST, "" for none; cut to
 * fit) to @path. 0, or -1 if it is not TNC2. */
int aprs_tnc2_split(const char *t, int len, char src[APRS_CALL], char path[APRS_PATH]);

struct aprs_heard {
    char call[APRS_CALL];
    char path[APRS_PATH];
    uint32_t at;                        /* the caller's clock when put */
    uint32_t used;                      /* put's count then: 0 free */
};

struct aprs_paths {
    struct aprs_heard e[APRS_PATHS];
    uint32_t n;                         /* puts so far */
};

void aprs_paths_put(struct aprs_paths *p, const char *call, const char *path, uint32_t at);
/* @call's last frame, 0 if not kept */
const struct aprs_heard *aprs_paths_get(const struct aprs_paths *p, const char *call);

/* ---- what the page shows ---- */
/* "45s", "12m", "3h", "2d" */
void aprs_age_text(uint32_t s, char *out, int cap);
/* 0..359 degrees true to "N", "NE" .. "NW" */
const char *aprs_compass(int deg);

/* the radar's metres a pixel: 1-2-5 steps from APRS_SCALE_MIN to
 * APRS_SCALE_MAX; @steps on from @m_per_px (moved to a step first) */
#define APRS_SCALE_MIN 5u
#define APRS_SCALE_MAX 50000u
uint32_t aprs_scale_step(uint32_t m_per_px, int steps);

/* @n keys sorted smallest first into @order (0..n-1), equal keys in their
 * order (the station list: by age, newest first) */
void aprs_order(const uint32_t *key, int n, uint16_t *order);

#endif
