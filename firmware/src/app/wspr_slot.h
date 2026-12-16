/* WSPR receive's pure parts (wspr_slot.c), for the host tests: the
 * two-minute UTC slots, the 16 to 12 kHz conversion of the receive audio,
 * the spots kept for the screen, and the distance and bearing between two
 * Maidenhead locators (integers only: no FPU, no libm). No RTOS, no radio. */
#ifndef WSPR_SLOT_H
#define WSPR_SLOT_H

#include <stdint.h>

#define WSPR_SLOT_MS  120000            /* a slot: two minutes from an even UTC minute */
#define WSPR_LATE_MS  6000              /* a slot joined up to this late, from the audio kept */
#define WSPR_SPOTS    32                /* the spots kept */

/* A slot to start now: @utc_ms (UTC ms of the day, ft8_rx_utc_ms) is
 * WSPR_LATE_MS or less into one. The ms into it, or -1: wait (or no time). */
int wspr_slot_late(int32_t utc_ms);
/* seconds until the next slot starts; -1 no time */
int wspr_slot_wait_s(int32_t utc_ms);

/* 16 kHz in, 12 kHz out: up by 3, a 48-tap low-pass at 48 kHz (5 kHz,
 * Blackman; flat to 3 kHz, 80 dB down from 8 kHz), down by 4. Three
 * samples out for every four in. */
#define WSPR_RS_HIST 17
struct wspr_rs {
    int16_t x[WSPR_RS_HIST];            /* the newest first */
    int e;                              /* 48 kHz: this input's place less the next output's */
};
void wspr_rs_reset(struct wspr_rs *r);
/* a sample in; 1 and *@out a sample out, or 0 */
int wspr_rs_put(struct wspr_rs *r, int16_t in, int16_t *out);

struct wspr_spot {
    char call[7];
    char grid[5];                       /* four characters */
    int8_t dbm;
    uint8_t heard;                      /* the same call, grid and power in this many slots kept */
    int16_t snr_db;
    int16_t dt_ds;                      /* start against 1 s into the slot, tenths of a second */
    int32_t freq_dhz;                   /* audio of the lowest tone, tenths of a Hz */
    uint32_t dial_hz;                   /* the dial when it was heard */
    uint32_t slot_s;                    /* the slot's start, UTC seconds of the day */
    int32_t km;                         /* from our grid; -1 not known */
    int16_t deg;                        /* its bearing from us, 0..359 */
};

/* the spots: a ring, spot i of all those ever put while i > seq - WSPR_SPOTS */
struct wspr_spots {
    struct wspr_spot s[WSPR_SPOTS];
    uint32_t seq;
};

/* puts @x, its heard counted: one more than the newest kept from an
 * earlier slot with the same call, grid and power (WSPR has no CRC: a
 * spot heard once may be a false decode) */
void wspr_spots_put(struct wspr_spots *l, struct wspr_spot *x);
int wspr_spots_get(const struct wspr_spots *l, uint32_t i, struct wspr_spot *out);   /* 0, or -1 */

/* a spot's audio Hz: the middle of its four tones (1.46 Hz apart), rounded */
int wspr_spot_hz(const struct wspr_spot *x);
/* a spot of the slot starting @slot_s (UTC s of the day) still shown at
 * UTC @utc_ms: in its slot or the two after it (6 minutes; it is decoded
 * after its slot ends), past midnight too; 0 with no time (< 0) */
int wspr_recent(uint32_t slot_s, int32_t utc_ms);

/* a locator's centre (4 or 6 characters, "FN41", "FN41hl"), micro-degrees;
 * 0, or -1 not a locator */
int wspr_grid_pos(const char *g, int32_t *lat_udeg, int32_t *lon_udeg);
/* the great circle from @from to @to: km and the bearing (0..359 degrees
 * from north); 0, or -1 */
int wspr_path(const char *from, const char *to, int32_t *km, int *deg);

#endif
