/* Filters and oscillators for the receive machines (filt.c). */

#ifndef FILT_H
#define FILT_H

#define FS 48000.0f             /* the sample rate: one per audio frame */

/* A low-pass of biquads designed for any cut-off at run time, in one of
   the shapes of filt_proto.h (tools/filters/design.py):
     LP_SHARP  order 8, elliptic: 0.5 dB ripple to the cut-off, 80 dB
               down from 1.31 times it (four biquads; the default)
     LP_SOFT   order 10, inverse Chebyshev: no ripple, 6 dB down where
               SHARP is, 80 dB down from 1.51 times the cut-off, less
               ringing (five biquads)
   One per real signal: a complex one takes two with the same
   coefficients (lp_copy). */
#include "filt_proto.h"

struct lp {
  int n;                        /* the sections in use */
  float c[LP_NBQ][5];           /* b0, b1, b2, a1, a2 (a0 = 1) */
  float s1[LP_NBQ], s2[LP_NBQ]; /* states, transposed direct form II */
};

/* The coefficients for cut-off hz (25 Hz .. 0.45 FS), states to zero:
   SHARP, and the shape asked for (not known: SHARP). */
void lp_design(struct lp *f, float hz);
void lp_design_shape(struct lp *f, float hz, int shape);

/* f's coefficients into g, g's states to zero. */
void lp_copy(struct lp *g, const struct lp *f);

/* One sample through the filter. */
float lp_run(struct lp *f, float x);

/* A complex oscillator, e^(j 2 pi hz n / FS), by rotation. */
struct nco {
  float c, s;                   /* the value now */
  float dc, ds;                 /* the step */
};

void nco_set(struct nco *o, float hz);

/* The next value into o->c, o->s. */
void nco_step(struct nco *o);

/* sin and cos for |x| <= pi (to 2e-5), and atan2 (to 2e-6 rad). */
float sin_(float x);
float cos_(float x);
float atan2_(float y, float x);

/* sqrt for x >= 0, to float precision */
float sqrt_(float x);

#endif
