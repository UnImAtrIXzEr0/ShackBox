/* The transmitter's peak limiter (txlim.c): keeps the complex baseband's
   envelope |z| at or below a ceiling, with smooth gain changes. */

#ifndef TXLIM_H
#define TXLIM_H

/* The ceiling, as a fraction of the transmit IF's full scale.
   Provenance: tx.c's notes [HW, 2026-12-11, 438.5 and 145.5 MHz, RF
   POWER 10 %]: the RF output follows |z| linearly up to about 0.03 of
   full scale; above it the radio's analog ALC holds the power near the
   RF POWER setting. Measured on UHF/VHF at 10 % only.
   TODO(bench): set from the two-tone test (src/dsp/TX_AUDIO.md, bench
   step B6): the |z| where IM3 reaches about -30 dBc, on HF and at 10,
   50 and 100 % RF POWER. */
#define LIM_CEIL 0.03f
/* The most the bench word (7E 10 LLLL, tx.c) may set it to: 6.4 dB
   above LIM_CEIL, to see past the linear range on the bench; FM and CW
   already send 0.25. */
#define LIM_CEIL_MAX 0.0625f

/* The look-ahead: two moving averages of LIM_M samples each (a
   triangular attack 2 LIM_M - 1 samples long, about 2 ms), the signal
   delayed by LIM_DELAY samples to meet its gain. */
#define LIM_M 48
#define LIM_HOLD (2 * LIM_M - 1)        /* the minimum's window, samples */
#define LIM_DELAY (2 * LIM_M - 2)       /* samples (1.96 ms) */
/* The release: the gain back towards 1 with this time constant */
#define LIM_RELEASE_S 0.1f

void lim_reset(void);                   /* states cleared: at each transmission's start */
void lim_ceiling(float c);              /* 0: LIM_CEIL; clamped to LIM_CEIL_MAX */
float lim_get_ceiling(void);

/* One sample: *zi + j *zq in, the limited sample LIM_DELAY samples
   earlier out in their place. */
void lim_run(float *zi, float *zq);

float lim_gain(void);                   /* the gain applied to the last sample out */
/* the least gain since the last call (then 1 again), for an ALC meter */
float lim_least(void);
/* times the level guard (the hard ceiling after the limiter) acted, or
   a non-finite sample was zeroed: should stay 0 */
extern int lim_guard_hits;

#endif
