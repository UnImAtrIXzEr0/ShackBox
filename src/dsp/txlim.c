/* The transmitter's peak limiter (txlim.h), after SSB's Weaver stage.

   Why on |z|, not on the audio: an SSB signal's envelope is not its
   audio's. The Weaver stage's low-pass (and the Hilbert pair it makes in
   effect) gives peaks the audio did not have: a square wave clipped to
   1 comes out with |z| well above 1 times the level. Limiting the audio
   would not bound what reaches the FPGA; limiting |z| does, and the
   gain, real and the same on I and Q, keeps the phase: what it adds is
   only the spectrum of the gain's changes around each component, narrow
   when the gain is smooth.

   The design: a look-ahead limiter with a guaranteed ceiling.
     r[n] = min(1, C / |z[n]|)            the gain sample n needs
     m[n] = min r[n - H + 1 .. n]          H = LIM_HOLD
     h[n] = min(m[n], h[n-1] + (1 - h[n-1]) k)    the release, k = 1 / (T FS)
     g[n] = h averaged over LIM_M samples, twice (a triangle 2 LIM_M - 1 long)
     out[n] = g[n] z[n - LIM_DELAY]
   Every h[j] that g[n] averages, j in n - 2 LIM_M + 2 .. n, is at most
   r[n - LIM_DELAY], as that sample is inside each of their windows
   (H = 2 LIM_M - 1): so g[n] <= r[n - LIM_DELAY] and
   |out[n]| <= C. The gain goes down along a smooth triangle-filtered
   curve before the peak arrives, and back up at the release rate.

   A level guard after it: |out| above C (by float rounding alone, a
   part in 10^7) is scaled back to C; a non-finite input sample becomes
   0. lim_guard_hits counts the second, and the first when it is more
   than rounding (a bug): the host test (src/tests/test_ssb_tx.c) holds
   it at 0.

   Measured on the host (test_ssb_tx.c): a burst 12 dB over, and random
   bursts up to 20 dB over: |out| at most C (1 + 1.5e-7). Two tones
   700 + 1900 Hz, 6 or 12 dB over: IM3 -130 dBc (the gain does not move:
   the beat's 0.83 ms period is inside the look-ahead window); 1000 +
   1300 Hz: IM3 -58 dBc at +6 dB, -50 dBc at +12 dB; a hard clip of |z|
   instead: -13 dBc.

   Cost: a few multiplies and adds a sample; the minimum's window is
   searched again (H samples) only when its minimum leaves the window
   while limiting. The moving sums are summed afresh once every LIM_M
   samples, so float rounding cannot pile up. */

#include "txlim.h"
#include "filt.h"

#define LIM_N 128                       /* the rings: a power of 2 > LIM_DELAY, LIM_HOLD */
#define LIM_K (1.0f / (LIM_RELEASE_S * FS))

static float lim_c = LIM_CEIL;
static float lim_zi[LIM_N], lim_zq[LIM_N];      /* z, for the delay */
static float lim_r[LIM_N];                      /* r, for the minimum */
static float lim_b1[LIM_M], lim_b2[LIM_M];      /* the two averages' inputs */
static float lim_s1, lim_s2;                    /* their sums */
static int lim_at, lim_bk;                      /* where in the rings */
static float lim_min;                           /* m */
static int lim_min_age;                         /* samples since m's sample */
static float lim_h;                             /* h */
static float lim_g = 1.0f, lim_low = 1.0f;
int lim_guard_hits;

void lim_reset(void)
{
  int k;

  for (k = 0; k < LIM_N; k++) {
    lim_zi[k] = lim_zq[k] = 0.0f;
    lim_r[k] = 1.0f;
  }
  for (k = 0; k < LIM_M; k++)
    lim_b1[k] = lim_b2[k] = 1.0f;
  lim_s1 = lim_s2 = (float)LIM_M;
  lim_at = lim_bk = 0;
  lim_min = lim_h = lim_g = 1.0f;
  lim_min_age = 0;
}

void lim_ceiling(float c)
{
  if (c <= 0.0f)
    c = LIM_CEIL;
  if (c > LIM_CEIL_MAX)
    c = LIM_CEIL_MAX;
  lim_c = c;
}

float lim_get_ceiling(void)
{
  return lim_c;
}

float lim_gain(void)
{
  return lim_g;
}

float lim_least(void)
{
  float g = lim_low;

  lim_low = 1.0f;
  return g;
}

void lim_run(float *zi, float *zq)
{
  float p = *zi * *zi + *zq * *zq, r = 1.0f, a, b;
  int k, j;

  if (!(p <= 1e30f)) {          /* not a number, or infinite: nothing */
    *zi = *zq = 0.0f;
    r = 0.0f;
    lim_guard_hits++;
  } else if (p > lim_c * lim_c) {
    r = lim_c / sqrt_(p);
  }
  lim_zi[lim_at] = *zi;
  lim_zq[lim_at] = *zq;
  lim_r[lim_at] = r;

  /* m: the least r of the last LIM_HOLD */
  if (r <= lim_min) {
    lim_min = r;
    lim_min_age = 0;
  } else if (++lim_min_age >= LIM_HOLD) {
    lim_min = r;
    lim_min_age = 0;
    for (k = 1; k < LIM_HOLD; k++) {
      a = lim_r[(lim_at - k) & (LIM_N - 1)];
      if (a < lim_min) {
        lim_min = a;
        lim_min_age = k;
      }
    }
  }
  /* h: the release, never above m */
  lim_h += (1.0f - lim_h) * LIM_K;
  if (lim_h > lim_min)
    lim_h = lim_min;

  /* g: h averaged twice over LIM_M */
  lim_s1 += lim_h - lim_b1[lim_bk];
  lim_b1[lim_bk] = lim_h;
  a = lim_s1 * (1.0f / LIM_M);
  lim_s2 += a - lim_b2[lim_bk];
  lim_b2[lim_bk] = a;
  if (++lim_bk == LIM_M) {
    lim_bk = 0;
    lim_s1 = lim_s2 = 0.0f;     /* the sums afresh */
    for (k = 0; k < LIM_M; k++) {
      lim_s1 += lim_b1[k];
      lim_s2 += lim_b2[k];
    }
  }
  lim_g = lim_s2 * (1.0f / LIM_M);
  if (lim_g < lim_low)
    lim_low = lim_g;

  j = (lim_at - LIM_DELAY) & (LIM_N - 1);
  a = lim_g * lim_zi[j];
  b = lim_g * lim_zq[j];
  lim_at = (lim_at + 1) & (LIM_N - 1);

  /* the level guard: g <= r by design, so only rounding (a part in
     10^7) gets here; counted when it is more than that */
  p = a * a + b * b;
  if (p > lim_c * lim_c) {
    if (p > 1.0001f * lim_c * lim_c)
      lim_guard_hits++;
    r = lim_c / sqrt_(p);
    a *= r;
    b *= r;
  }
  *zi = a;
  *zq = b;
}
