/* The scope's 3D view (scope3d.h).
 *
 * The projection: sweep i (0 the newest) lies at depth z = 1 + 2 i / (N-1)
 * (Q8 below: 256..768), so the oldest is a third the size of the newest.
 * A point x across the window maps to the screen column cx + (x - cx) / z;
 * its base row and its height shrink the same way, towards a vanishing
 * point above the picture, so the back edge stays inside the top with
 * room for its peaks.
 *
 * Hidden lines: the sweeps are drawn front to back, keeping for each
 * column the highest row drawn so far (a "floating horizon"); a sweep
 * shows only where it rises above that. Its top pixel gets the level's
 * colour, the column under it a darker one down to what is already there,
 * so each sweep is a lit crest over a shaded side. The station is marked on
 * each sweep's crest, so its line follows the surface back. */
#include "scope3d.h"

#define Z0    256                       /* the front's depth, Q8 */
#define ZSPAN 512                       /* the back's: Z0 + ZSPAN */
#define AMP   45                        /* a full-scale peak at the front: this % of the height */
#define SIDE  180                       /* the side under a crest: its colour x SIDE/256 */
#define FOG   150                       /* the back sweep's colours x (256 - FOG)/256 */

static uint16_t shade(uint16_t c, int f)        /* @c x f/256 */
{
    int r = c >> 11, g = c >> 5 & 0x3F, b = c & 0x1F;

    return (uint16_t)((r * f >> 8) << 11 | (g * f >> 8) << 5 | (b * f >> 8));
}

void scope3d_clear(struct scope3d *d)
{
    d->newest = 0;
    d->count = 0;
}

void scope3d_push(struct scope3d *d, const uint8_t *levels, int n)
{
    uint8_t *l;

    if (n <= 0)
        return;
    d->newest = (d->newest + 1) % S3D_LINES;
    if (d->count < S3D_LINES)
        d->count++;
    l = d->line[d->newest];
    for (int c = 0; c < S3D_COLS; c++) {
        int a = c * n / S3D_COLS, b = (c + 1) * n / S3D_COLS, m = 0;

        if (b <= a)
            b = a + 1;
        for (int k = a; k < b && k < n; k++)
            if (levels[k] > m)
                m = levels[k];
        l[c] = (uint8_t)m;
    }
}

/* the front's full-scale height, pixels */
static int amp_of(int h)
{
    return h * AMP / 100;
}

int scope3d_front_y(int h, int level)
{
    return h - 1 - level * amp_of(h) / 255;
}

void scope3d_draw(const struct scope3d *d, uint16_t *px, int stride, int w, int h,
                  const uint16_t *lut, uint16_t bg, int marker_x, uint16_t marker)
{
    static int16_t horizon[S3D_MAXW];   /* each column's highest row drawn */
    int amp = amp_of(h), front = h - 1, cx = w / 2;
    int zb = Z0 + ZSPAN, back, vy, n = d->count;

    if (w > S3D_MAXW)
        w = S3D_MAXW;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            px[y * stride + x] = bg;
    if (w <= 0 || h < 4)
        return;
    for (int x = 0; x < w; x++)
        horizon[x] = (int16_t)h;
    /* the back sweep's base: just low enough for its full-scale peak to
     * fit; then the vanishing row that puts it there */
    back = amp * Z0 / zb + 1;
    vy = (back * zb - front * Z0) / (zb - Z0);

    for (int i = 0; i < n; i++) {
        const uint8_t *l = d->line[(d->newest - i + S3D_LINES) % S3D_LINES];
        int z = Z0 + (S3D_LINES > 1 ? ZSPAN * i / (S3D_LINES - 1) : 0);
        int base = vy + (front - vy) * Z0 / z, a = amp * Z0 / z;
        int fog = 256 - FOG * i / (S3D_LINES > 1 ? S3D_LINES - 1 : 1);
        /* the columns this sweep covers on the screen; the station's */
        int x0 = cx - cx * Z0 / z, x1 = cx + (w - cx) * Z0 / z;
        int mx = marker_x >= 0 && marker_x < w ? cx + (marker_x - cx) * Z0 / z : -1;

        if (x0 < 0)
            x0 = 0;
        if (x1 > w)
            x1 = w;
        for (int x = x0; x < x1; x++) {
            int sx = cx + (x - cx) * z / Z0;            /* the window's column */
            int c, top, bottom;

            if (sx < 0 || sx >= w)
                continue;
            c = sx * S3D_COLS / w;
            top = base - l[c] * a / 255;
            if (top < 0)
                top = 0;
            bottom = horizon[x] - 1;            /* down to the sweep in front: a solid surface */
            if (top > bottom)
                continue;
            /* the crest, or the station's mark on it */
            px[top * stride + x] = x == mx ? marker : shade(lut[l[c]], fog);
            for (int y = top + 1; y <= bottom; y++)
                px[y * stride + x] = shade(lut[l[c]], fog * SIDE >> 8);
            horizon[x] = (int16_t)top;
        }
    }
}
