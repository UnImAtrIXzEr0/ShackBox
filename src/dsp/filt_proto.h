/* The receive low-pass's analog prototypes, for filt.c's lp_design().
   Made by tools/filters/design.py --header; do not edit (see there for
   the designs and their sources). Rows: z0, p1, p0 of
   (s^2 + z0) / (s^2 + p1 s + p0), cut-off 1 rad/s. */

#ifndef FILT_PROTO_H
#define FILT_PROTO_H

#define LP_SHARP 0
#define LP_SOFT 1
#define LP_SHAPES 2
#define LP_NBQ 5                /* the most sections a shape has */

/* the tables: in filt.c alone */
#ifdef FILT_PROTO_TABLES
static const int proto_n[LP_SHAPES] = { 4, 5 };

static const float proto[LP_SHAPES][LP_NBQ][3] = {
  {                             /* SHARP */
    { 1.760005996f, 0.529910839f, 0.133505753f },
    { 2.207976672f, 0.367644763f, 0.475036655f },
    { 4.225032151f, 0.187412049f, 0.826059218f },
    { 30.382475048f, 0.054690926f, 1.008610561f },
    { 0.000000000f, 0.000000000f, 0.000000000f },
  },
  {                             /* SOFT */
    { 2.337710212f, 2.524926963f, 1.663490296f },
    { 2.872557694f, 2.011289106f, 1.468875530f },
    { 4.561004743f, 1.342110850f, 1.235079075f },
    { 11.064632618f, 0.743368503f, 1.065488507f },
    { 93.189213308f, 0.236110262f, 0.982140908f },
  },
};
#endif

#endif
