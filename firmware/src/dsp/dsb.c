/* The DSB receive machine (rx.h): double sideband, suppressed carrier
   (receive only: docs/DSB_ISB.md).

   A DSB station sends m(t) cos(w t): both sidebands, no carrier. Tuned
   to its (missing) carrier, the IQ is z = m e^(j p), with p the
   transmitter's phase against ours, which drifts. Re(z) alone, a
   product detector, gives m cos p: it fades in and out as p moves (at a
   1 Hz tuning error, twice a second). So the phase is tracked by a Costas
   loop (J. P. Costas, "Synchronous communications", Proc. IRE 44, 1956;
   any communications text, e.g. Proakis, "Digital Communications",
   "Carrier recovery"): z is turned back by the loop's phase t,
   y = z e^(-j t), and Re(y) Im(y) = m^2 sin(2 (p - t)) / 2 steers t
   towards p (or p + pi: the audio upside down, which sounds the same).
   Divided by the signal's mean power the error is about p - t in
   radians whatever the level. A second-order loop (proportional and
   integral) follows a tuning error of up to LOOP_PULL Hz; the tuning
   (the dial, the 11 word's BFO: 0 here) sets where 0 Hz is.

       z --> low-pass hi (both sides) --> x e^(-j t) --> Re --> DC blocker
               --> x AGC gain (on |y|)
                                     `--> Re Im / power --> loop --> t

   The passband is about the carrier, as AM's: the 20 word gives -hi ..
   +hi (radio.c sends +-3 kHz). The DC blocker takes out what a carrier
   left in by the transmitter would give once the loop holds it. */

#include "rx.h"
#include "filt.h"

#ifndef PI
#define PI 3.14159265f
#endif

#define K_DC 0.996f             /* DC blocker pole: about 30 Hz */
/* The loop: natural frequency LOOP_HZ, damping 0.707; its gains, for a
   phase detector of gain 1 (rad/rad) at FS:
     Kp = 2 zeta wn / FS,  Ki = (wn / FS)^2 */
#define LOOP_HZ   12.0f
#define LOOP_KP   (2.0f * 0.7071f * 2.0f * PI * LOOP_HZ / FS)
#define LOOP_KI   ((2.0f * PI * LOOP_HZ / FS) * (2.0f * PI * LOOP_HZ / FS))
#define LOOP_PULL 60.0f         /* Hz: the loop's frequency held within +-this */
/* The power the error is divided by: up within about 10 ms, down by e in
   a second, so a silence (noise alone) moves the loop little */
#define K_POW     0.002f
#define POW_DECAY 0.99997917f   /* exp(-1 / (1 s * FS)) */
#define POW_FLOOR 1e-12f        /* (-120 dB): no division by 0 */

static struct lp lp_i, lp_q;
static float th, w;             /* the loop's phase, rad; its frequency, rad a sample */
static float held;              /* |y|^2, held (K_POW, POW_DECAY) */
static float yi1, h;            /* the blocker's last input; its output */
static float pwr;

static void dsb_reset(const struct rx_setup *s)
{
  lp_design_shape(&lp_i, s->hi > 0.0f ? s->hi : 3000.0f, s->shape);
  lp_copy(&lp_q, &lp_i);
  agc_reset(s->agc_s);
  th = w = held = yi1 = h = pwr = 0.0f;
}

static float dsb_frame(const struct rx_frame *f)
{
  float x, y, a, b, c, sn, yi, yq, e, wmax;

  rx_iq(f, &x, &y);
  a = lp_run(&lp_i, x);
  b = lp_run(&lp_q, y);
  pwr = a * a + b * b;
  /* y = (a + jb) e^(-j th) */
  c = cos_(th);
  sn = sin_(th);
  yi = a * c + b * sn;
  yq = b * c - a * sn;
  /* the loop: the error, then the phase and frequency */
  if (pwr > held)
    held += (pwr - held) * K_POW;
  else
    held *= POW_DECAY;
  e = yi * yq / (held + POW_FLOOR);
  if (e > 1.0f)
    e = 1.0f;                   /* a burst cannot throw the loop */
  if (e < -1.0f)
    e = -1.0f;
  w += LOOP_KI * e;
  wmax = 2.0f * PI * LOOP_PULL / FS;
  if (w > wmax)
    w = wmax;
  if (w < -wmax)
    w = -wmax;
  th += w + LOOP_KP * e;
  if (th > PI)
    th -= 2.0f * PI;
  if (th < -PI)
    th += 2.0f * PI;
  /* the audio: Re(y), the carrier's DC out, at the AGC's gain; times 2
     as SSB's (ssb.c), so both are about as loud */
  h = yi - yi1 + K_DC * h;
  yi1 = yi;
  return 2.0f * h * agc_gain(sqrt_(pwr));
}

static float dsb_power(void)
{
  return pwr;
}

const struct rx_machine rx_dsb = { "DSB", dsb_reset, dsb_frame, dsb_power };
