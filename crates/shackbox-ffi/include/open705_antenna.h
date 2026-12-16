/* Antenna SWR sweep for Open705, in Rust (shackbox-modes, crates/antenna and
 * crates/shackbox-ffi/src/ant_if.rs). Logic only: it tells the radio code
 * what to do and takes the SWR meter's reading. Setting a very low power,
 * keying the transmitter and reading the meter are the radio code's job.
 * It sends a carrier: bench-test into a dummy load first. Call from the
 * task that runs the modes, never from an interrupt. No float by value. */
#ifndef OPEN705_ANTENNA_H
#define OPEN705_ANTENNA_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Nothing can be swept until ranges are allowed (bands you may transmit in). */
void o705_ant_allow_clear(void);
int  o705_ant_allow_add(uint32_t low_hz, uint32_t high_hz);   /* 0 or -1 */
void o705_ant_set_trip(int swr_x10);   /* 3 readings in a row at or above stop it; default 100 */

/* 0, -1 bad shape (points 2..101), -2 outside the allowed ranges, -3 more
 * than 10 s of carrier in all (points * settle_ms) */
int  o705_ant_plan(uint32_t start_hz, uint32_t stop_hz, int points, int settle_ms);
int  o705_ant_start(void);             /* 0, or -1 (no plan, or running) */
void o705_ant_abort(void);

/* Call every few ms while the state is 1 (and once more after it changes,
 * to get the stop). Returns 0 nothing, 1 set o705_ant_freq_hz() and
 * transmit (stay keyed if already), 2 stop transmitting. */
int      o705_ant_tick(int dt_ms, int swr_x10);
uint32_t o705_ant_freq_hz(void);
int      o705_ant_state(void);         /* 0 idle, 1 running, 2 done, 3 aborted, 4 tripped (no antenna) */

int      o705_ant_count(void);         /* readings so far */
int      o705_ant_reading(int i);      /* SWR x10 at point i, or -1 */
uint32_t o705_ant_point_hz(int i);     /* frequency of point i, 0 if none */
int      o705_ant_max_points(void);

typedef struct {
    int32_t  min_index;
    uint32_t min_hz;
    int32_t  min_swr_x10;
    uint32_t bw_2_hz;       /* Hz under 2.0:1 around the minimum, 0 if the minimum is over 2.0 */
    uint32_t bw_15_hz;      /* Hz under 1.5:1 */
    uint8_t  bw_2_clipped;  /* 1: runs off an end of the sweep, so really wider */
    uint8_t  bw_15_clipped;
} o705_ant_summary_t;

int  o705_ant_summary(o705_ant_summary_t *out);   /* 0, or -1 if no readings */

#ifdef __cplusplus
}
#endif
#endif
