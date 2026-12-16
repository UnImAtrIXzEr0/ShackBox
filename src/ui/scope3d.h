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

/* The auto look (scope3d_auto_*): each line's noise floor, its
 * S3D_FLOOR_PCT percentile (a histogram of the 256 levels, no sort),
 * smoothed over about S3D_FLOOR_LINES lines; the levels drawn relative to
 * it, the floor S3D_FLOOR_BASE up from the bottom; and the colours dark
 * near it (scope3d_auto_lut), so the noise is a dark floor, not a blue
 * carpet. The peak trace: the front's highest level of each column,
 * held S3D_PEAK_HOLD lines (about 1 s at the radio's 10 lines a second),
 * then sinking S3D_PEAK_DECAY a line. */
#define S3D_FLOOR_PCT   20
#define S3D_FLOOR_LINES 8               /* a power of 2 */
#define S3D_FLOOR_BASE  8
#define S3D_PEAK_HOLD   10
#define S3D_PEAK_DECAY  4
#define S3D_PEAK_OVER   24              /* the trace drawn this far over the floor and up (about 5.6 dB) */

struct scope3d {
    uint8_t line[S3D_LINES][S3D_COLS];  /* a ring of sweeps, levels 0..255 */
    int newest;                         /* the newest one's index */
    int count;                          /* how many there are, 0..S3D_LINES */
    uint8_t peak[S3D_COLS];             /* the peak trace (scope3d_push) */
    uint8_t hold[S3D_COLS];             /* lines left before it sinks */
    int floor16;                        /* the smoothed floor x 16; -1 none yet */
};

/* none kept */
void scope3d_clear(struct scope3d *d);
/* a new sweep of @n levels (any n): each of its columns keeps the highest
 * level of the part of the sweep it covers, so a narrow signal stays;
 * the peak trace follows it */
void scope3d_push(struct scope3d *d, const uint8_t *levels, int n);
/* The history moved @bins columns, as the window moved @bins columns up
 * in frequency (CENTER mode, a new station): what was at column c is now
 * at c - @bins, so a station stays in its lane; the columns that come in
 * are level 0. The peak trace moves with it. Half the width or more: the
 * history and the trace start again (the floor stays). */
void scope3d_shift(struct scope3d *d, int bins);
/* The window's centre moved @d_hz in a window @span_hz across: the whole
 * columns (S3D_COLS of them across) to shift by now; *@rest carries the
 * remainder (Hz x S3D_COLS, start at 0) to the next move, so 10 Hz steps
 * add up. 0 with no span. */
int scope3d_shift_cols(int64_t *rest, int64_t d_hz, uint32_t span_hz);
/* the level that @pct % of @l[0..n) are at or under (0..255; 0 for n 0) */
int scope3d_percentile(const uint8_t *l, int n, int pct);
/* the floor of a new line @l[0..n), smoothed over the lines before (the
 * first one taken as it is); scope3d_clear starts again */
int scope3d_auto_floor(struct scope3d *d, const uint8_t *l, int n);
/* @level relative to @floor: the floor at S3D_FLOOR_BASE, clipped 0..255 */
static inline int scope3d_auto_level(int level, int floor)
{
    int v = level - floor + S3D_FLOOR_BASE;

    return v < 0 ? 0 : v > 255 ? 255 : v;
}
/* @lut darkened near the bottom, for the auto look: a sixth bright at
 * the floor and under, full from 48 levels (11 dB) over it; into @out[256] */
void scope3d_auto_lut(const uint16_t *lut, uint16_t *out);
/* The picture, @w x @h pixels (w <= S3D_MAXW) at @px with @stride pixels a
 * row: @bg, then the sweeps in @lut's colours (level -> RGB565), darker
 * the further back. @marker_x: the station's column at the front (-1:
 * none), marked in @marker on each sweep's crest where it shows. */
void scope3d_draw(const struct scope3d *d, uint16_t *px, int stride, int w, int h,
                  const uint16_t *lut, uint16_t bg, int marker_x, uint16_t marker);

/* What goes over the sweeps, in front columns (the window's, 0..w-1) */
struct scope3d_marks {
    int vfo_x;                          /* the station's column; -1 none */
    uint16_t vfo;                       /* its line's colour */
    /* the receive passband, columns [pb_x0, pb_x1) (may reach past the
     * edges; pb_x1 <= pb_x0: none): a lane of lighter surface from the
     * front to the back, at least a pixel wide at every depth */
    int pb_x0, pb_x1;
    int peak_min;                       /* the front peak trace where it is this level or over, 0: none */
    uint16_t peak_c;                    /* ... its colour */
};
/* scope3d_draw with the marks */
void scope3d_draw_marks(const struct scope3d *d, uint16_t *px, int stride, int w, int h,
                        const uint16_t *lut, uint16_t bg, const struct scope3d_marks *m);
/* @c a quarter of the way to white: the lane's surface */
static inline uint16_t scope3d_tint(uint16_t c)
{
    return (uint16_t)(((c >> 1) & 0x7BEF) + ((c >> 2) & 0x39E7) + 0x39E7);
}
/* The passband @lo_hz..@hi_hz (from the station, scope3d_marks) as front
 * columns of a window @w wide showing @span_hz with the station at column
 * @vfo_x: *@x0 < *@x1, at least one column; 0 when there is none
 * (lo >= hi, no span) */
int scope3d_lane(int vfo_x, int lo_hz, int hi_hz, uint32_t span_hz, int w, int *x0, int *x1);
/* the row of a level's top in the newest (front) sweep, for labels */
int scope3d_front_y(int h, int level);

#endif
