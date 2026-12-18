/* The ISB receive machine (rx.h): independent sidebands, two programmes
   on one suppressed carrier, the upper sideband and the lower (receive
   only: docs/DSB_ISB.md).

   Each side is SSB's Weaver demodulator (ssb.c) on its own: the passband
   [lo, hi] (audio Hz, the 20 word: radio.c sends 300 .. 3000), centred
   on fa = (lo + hi) / 2, is at +fa (upper) and -fa (lower) at baseband.
   One oscillator e^(-j 2 pi fa n / FS) serves both shifts down (the
   lower's is its conjugate) and both shifts up:

       z --> x e^(-j 2 pi fa n) --> low-pass (hi - lo) / 2 --> Re(u e^(+j..))   upper
         `-> x e^(+j 2 pi fa n) --> low-pass (hi - lo) / 2 --> Re(l e^(-j..))   lower

   The other side's audio is 80 dB down (SHARP) a little way outside the
   passband, as in SSB.

   Where the audio goes: the speaker codec's two slots carry one signal
   (main.c: mono, as far as the jack is known; docs/DSB_ISB.md
   "Stereo"), so the mode code says what is heard:
       RX_ISB    both sides mixed, each at half
       RX_ISB_U  the upper side alone
       RX_ISB_L  the lower side alone
   Both sides are demodulated whichever is heard (the S-meter is the
   whole passband's power; isb_side() has each side's last sample). The
   AGC follows what is heard: the side alone, or the louder of the two. */

#include "rx.h"
#include "filt.h"

static struct lp lp_ui, lp_uq, lp_li, lp_lq;   /* upper and lower, I and Q */
static struct nco down, up;     /* e^(-j 2 pi fa n), e^(+j 2 pi fa n) */
static int heard;               /* the mode code: RX_ISB, RX_ISB_U, RX_ISB_L */
static float pwr;
static float side_u, side_l;    /* the last samples of each side, before the AGC */

static void isb_reset(const struct rx_setup *s)
{
  float lo = s->lo > 0.0f ? s->lo : 300.0f, hi = s->hi > lo ? s->hi : 3000.0f;
  float fa = 0.5f * (lo + hi);

  heard = s->mode;
  lp_design_shape(&lp_ui, 0.5f * (hi - lo), s->shape);
  lp_copy(&lp_uq, &lp_ui);
  lp_copy(&lp_li, &lp_ui);
  lp_copy(&lp_lq, &lp_ui);
  nco_set(&down, -fa);
  nco_set(&up, fa);
  agc_reset(s->agc_s);
  pwr = side_u = side_l = 0.0f;
}

static float isb_frame(const struct rx_frame *f)
{
  float x, y, ua, ub, la, lb, pu, pl, v;

  rx_iq(f, &x, &y);
  /* upper: (x + jy)(c + js), the shift down by fa; lower: (x + jy)(c - js), up by fa */
  ua = lp_run(&lp_ui, x * down.c - y * down.s);
  ub = lp_run(&lp_uq, x * down.s + y * down.c);
  la = lp_run(&lp_li, x * down.c + y * down.s);
  lb = lp_run(&lp_lq, y * down.c - x * down.s);
  nco_step(&down);
  pu = ua * ua + ub * ub;
  pl = la * la + lb * lb;
  pwr = pu + pl;
  /* Re((a + jb)(c + js)) upper, Re((a + jb)(c - js)) lower; times 2, as SSB */
  side_u = 2.0f * (ua * up.c - ub * up.s);
  side_l = 2.0f * (la * up.c + lb * up.s);
  nco_step(&up);
  if (heard == RX_ISB_U)
    return side_u * agc_gain(sqrt_(pu));
  if (heard == RX_ISB_L)
    return side_l * agc_gain(sqrt_(pl));
  v = sqrt_(pu > pl ? pu : pl);
  return 0.5f * (side_u + side_l) * agc_gain(v);
}

static float isb_power(void)
{
  return pwr;
}

void isb_side(float *upper, float *lower)
{
  *upper = side_u;
  *lower = side_l;
}

const struct rx_machine rx_isb = { "ISB", isb_reset, isb_frame, isb_power };
