/* The mode detector on the radio (autoid_rx.c) for the scope's mode
 * labels (autoid.h): the receive audio (the DSP's 16 kHz remote-audio
 * feed, radio_audio_use RADIO_AUDIO_AUTOID) into a ring of its own
 * (autoid_rx_sample, from main.c's audio_sample), taken to 12 kHz
 * (sstv_pic.c's resampler) and given to shackbox-modes' detector
 * (include/shackbox_detect.h, linked from libshackbox_modes.a) in a task of
 * its own, "autoid", one over the idle task, as "ft8" and "dig".
 *
 * The task is made when the setting is turned on and ends when it is
 * turned off (its stack back to the heap). It runs the detector only
 * while radio_ui says AID_RUN (autoid_run): it claims the receivers' work
 * area (SBX_RXMODE_DETECT) then, and lets go at once otherwise, so FT8,
 * FT4 and WSPR always get it (they ask; the gui sees them and says
 * AID_BUSY within a frame; their claim meanwhile fails once and is tried
 * again). A new dial, RIT or mode starts the six seconds over, so each
 * answer is of audio heard on the dial it reports.
 *
 * Receive only: nothing here keys, tunes or changes the mode. */
#ifndef AUTOID_RX_H
#define AUTOID_RX_H

#include <stdint.h>
#include "autoid.h"

void autoid_rx_sample(int16_t s);       /* the radio task: a sample of the feed */
/* the gui task: what should run (enum autoid_run); the task made the
 * first time it is not AID_OFF, and it ends at AID_OFF */
void autoid_rx_want(int run);

struct autoid_rx_status {
    int task;                           /* the task is there */
    int run;                            /* what it was told (enum autoid_run) */
    int held;                           /* it holds the work area: detecting */
    int no_mem;                         /* the task not made: not the room in the heap */
    uint32_t seq;                       /* moves on with each answer */
    int code;                           /* the last answer: SBX_DET_*, -1 none */
    int confidence, freq_hz, shift_hz;
    uint32_t dial_hz;                   /* ... heard on this dial (the receiver's, with RIT) */
    int mode;                           /* ... in this mode (RADIO_*) */
    struct autoid_side side;            /* ... through this (radio_rx_side) */
    int pb_lo, pb_hi;                   /* ... and this passband (radio_rx_passband); lo >= hi none */
    uint32_t windows;                   /* answers since start */
    uint32_t last_us, worst_us;         /* the six seconds' analysis, the last and the slowest, us */
    uint32_t lost;                      /* audio dropped: the task fell behind, samples */
    uint32_t stack_free;                /* the task's stack never used, bytes */
};
void autoid_rx_status(struct autoid_rx_status *out);

#endif
