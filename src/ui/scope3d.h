/* The scope's 3D view (scope3d.c): the last sweeps as a landscape seen
 * from the front and a little above, the newest at the front edge, older
 * ones further back and smaller, as in a perspective drawing. A nearer
 * sweep hides what is behind it (each column is filled from its top down
 * to what is already drawn in front), so peaks read as ridges.
 *
 * No LVGL here: the picture goes into an RGB565 buffer the caller owns
 * (scope.c draws into the spectrum's), so the host tests can look at its
 * pixels. Integer arithmetic only. */
#ifndef UI_SCOPE3D_H
#define UI_SCOPE3D_H

#include <stdint.h>

#define S3D_LINES 48                    /* sweeps kept, front to back */
#define S3D_COLS  240                   /* each sweep's columns */
#define S3D_MAXW  480                   /* the widest picture */

struct scope3d {
    uint8_t line[S3D_LINES][S3D_COLS];  /* a ring of sweeps, levels 0..255 */
    int newest;                         /* the newest one's index */
    int count;                          /* how many there are, 0..S3D_LINES */
};

/* none kept */
void scope3d_clear(struct scope3d *d);
/* a new sweep of @n levels (any n): each of its columns keeps the highest
 * level of the part of the sweep it covers, so a narrow signal stays */
void scope3d_push(struct scope3d *d, const uint8_t *levels, int n);
/* The picture, @w x @h pixels (w <= S3D_MAXW) at @px with @stride pixels a
 * row: @bg, then the sweeps in @lut's colours (level -> RGB565), darker
 * the further back. @marker_x: the station's column at the front (-1:
 * none), marked in @marker on each sweep's crest where it shows. */
void scope3d_draw(const struct scope3d *d, uint16_t *px, int stride, int w, int h,
                  const uint16_t *lut, uint16_t bg, int marker_x, uint16_t marker);
/* the row of a level's top in the newest (front) sweep, for labels */
int scope3d_front_y(int h, int level);

#endif
