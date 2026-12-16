/* Labels in rows over a picture, none overlapping another (lanes.c): the
 * calls over the FT8 page's waterfall (app/ft8_view.h) and over the band
 * scope (scope.c). No LVGL: the host tests run it. */
#ifndef UI_LANES_H
#define UI_LANES_H

/* @n labels, label i @w[i] pixels wide, wanted centred on pixel @cx[i] of
 * a picture @width wide; the higher @rank first (the same: the lower i).
 * Each in the first of @lanes rows where it is @gap pixels or more from
 * the others, moved in from the edges: its left pixel into @x[i] and its
 * row into @lane[i], -1 no room. Returns how many have a place. */
int ui_lanes(int n, const int *cx, const int *w, const int *rank, int width, int lanes, int gap, int *x,
             int *lane);

#endif
