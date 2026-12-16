/* The scope's 3D view (scope3d.h).
 *
 * The projection: sweep i (0 the newest) lies at depth z = 1 + 2 i / (N-1)
 * (Q8 below: 256..768), so the oldest is a third the size of the newest.
 * A point x across the window maps to the screen column cx + (x - cx) / z;
 * its base row and its height shrink the same way, towards a vanishing
 * point above the picture, so the back edge stays inside the top with
 * room for its peaks.
 *
 * Between two sweeps the surface is filled in, one screen row at a time,
 * each column's level blended from the nearer sweep to the further one, so
 * a steady signal is a ridge with a straight top, not a row of spikes.
 *
 * Hidden lines: the rows are drawn front to back, keeping for each column
 * the highest row drawn so far (a "floating horizon"); a row shows only
 * where it rises above that. A real sweep's top pixel gets the level's
 * colour (its crest), the rest a darker one down to what is in front, so
 * each sweep is a lit line over a shaded surface. The station is marked
 * on every row's top, a line along the surface going back.
 *
 * The receive passband is a lane: where a row's column shows a part of
 * the window inside it, the surface is a quarter lighter (scope3d_tint),
 * so the lane narrows towards the back with everything else. It costs a
 * compare a column; no buffer of its own. */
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
    d->floor16 = -1;
    for (int c = 0; c < S3D_COLS; c++)
        d->peak[c] = d->hold[c] = 0;
}

/* @row moved @bins columns left (negative: right), 0 coming in */
static void shift_row(uint8_t *row, int bins)
{
    if (bins > 0) {
        for (int c = 0; c < S3D_COLS - bins; c++)
            row[c] = row[c + bins];
        for (int c = S3D_COLS - bins; c < S3D_COLS; c++)
            row[c] = 0;
    } else {
        for (int c = S3D_COLS - 1; c >= -bins; c--)
            row[c] = row[c + bins];
        for (int c = 0; c < -bins; c++)
            row[c] = 0;
    }
}

void scope3d_shift(struct scope3d *d, int bins)
{
    if (!bins)
        return;
    if (bins >= S3D_COLS / 2 || bins <= -S3D_COLS / 2) {
        d->count = 0;
        for (int c = 0; c < S3D_COLS; c++)
            d->peak[c] = d->hold[c] = 0;
        return;
    }
    for (int i = 0; i < d->count; i++)
        shift_row(d->line[(d->newest - i + S3D_LINES) % S3D_LINES], bins);
    shift_row(d->peak, bins);
    shift_row(d->hold, bins);
}

int scope3d_shift_cols(int64_t *rest, int64_t d_hz, uint32_t span_hz)
{
    int64_t cols;

    if (!span_hz)
        return 0;
    *rest += d_hz * S3D_COLS;
    cols = *rest / (int64_t)span_hz;    /* towards 0: the rest keeps its sign */
    *rest -= cols * (int64_t)span_hz;
    if (cols > S3D_COLS)                /* far: scope3d_shift clears either way */
        cols = S3D_COLS;
    if (cols < -S3D_COLS)
        cols = -S3D_COLS;
    return (int)cols;
}

int scope3d_percentile(const uint8_t *l, int n, int pct)
{
    uint16_t hist[256];
    int want = n * pct / 100, sum = 0, v = 0;

    for (int i = 0; i < 256; i++)
        hist[i] = 0;
    for (int i = 0; i < n; i++)
        hist[l[i]]++;
    /* the first level with more than want at or under it */
    while (v < 255 && (sum += hist[v]) <= want)
        v++;
    return n > 0 ? v : 0;
}

int scope3d_auto_floor(struct scope3d *d, const uint8_t *l, int n)
{
    int f = scope3d_percentile(l, n, S3D_FLOOR_PCT) * 16;

    if (d->floor16 < 0)
        d->floor16 = f;
    else                                /* a step of 1/S3D_FLOOR_LINES towards it */
        d->floor16 += (f - d->floor16) / S3D_FLOOR_LINES;
    return (d->floor16 + 8) >> 4;
}

void scope3d_auto_lut(const uint16_t *lut, uint16_t *out)
{
    for (int i = 0; i < 256; i++) {
        /* the floor and under it at 1/6, full 48 levels (11 dB) over it */
        int f = i <= S3D_FLOOR_BASE ? 40 : 40 + 216 * (i - S3D_FLOOR_BASE) / 48;

        out[i] = shade(lut[i], f > 256 ? 256 : f);
    }
}

/* the peak trace after a new front line */
static void peaks(struct scope3d *d)
{
    const uint8_t *l = d->line[d->newest];

    for (int c = 0; c < S3D_COLS; c++) {
        if (l[c] >= d->peak[c]) {
            d->peak[c] = l[c];
            d->hold[c] = S3D_PEAK_HOLD;
        } else if (d->hold[c]) {
            d->hold[c]--;
        } else {
            int v = d->peak[c] - S3D_PEAK_DECAY;

            d->peak[c] = (uint8_t)(v > l[c] ? v : l[c]);
        }
    }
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
    peaks(d);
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

/* what every row of the picture needs */
struct view {
    uint16_t *px;
    int stride, w, cx, vy, front, amp, marker_x;
    int pb0, pb1;                       /* the passband's front columns, [pb0, pb1) */
    const int16_t *cmap;                /* window column -> sweep column, 0..w */
    const uint16_t *lut;
    uint16_t marker;
};

/* One row of the surface at depth @z (Q8): the sweep @a blended towards
 * the one behind it, @b, by k/K (k 0: @a itself, its crest lit) */
static void strip(const struct view *v, int16_t *horizon, int z, const uint8_t *a,
                  const uint8_t *b, int k, int K, int fog)
{
    int base = v->vy + (v->front - v->vy) * Z0 / z, amp = v->amp * Z0 / z;
    int x0 = v->cx - v->cx * Z0 / z, x1 = v->cx + (v->w - v->cx) * Z0 / z;
    int mx = v->marker_x >= 0 && v->marker_x < v->w ? v->cx + (v->marker_x - v->cx) * Z0 / z : -1;

    if (x0 < 0)
        x0 = 0;
    if (x1 > v->w)
        x1 = v->w;
    for (int x = x0; x < x1; x++) {
        /* the part of the window this column shows, further back the more */
        int sx = v->cx + (x - v->cx) * z / Z0, sx2 = v->cx + (x + 1 - v->cx) * z / Z0;
        int c, c2, la = 0, lb = 0, level, top, bottom;
        uint16_t side, crest;

        if (sx < 0 || sx >= v->w)
            continue;
        if (sx2 <= sx)
            sx2 = sx + 1;
        c = v->cmap[sx];                            /* sx * S3D_COLS / w */
        c2 = v->cmap[sx2 < v->w ? sx2 : v->w];
        if (c2 <= c)
            c2 = c + 1;
        for (int j = c; j < c2; j++) {              /* its highest: a narrow signal stays */
            if (a[j] > la)
                la = a[j];
            if (b[j] > lb)
                lb = b[j];
        }
        /* (no division where there is nothing to blend: a divide is a
         * library call on the Cortex-A9) */
        level = k && la != lb ? (la * (K - k) + lb * k) / K : la;
        top = base - level * amp / 255;
        if (top < 0)
            top = 0;
        bottom = horizon[x] - 1;                    /* down to what is in front */
        if (top > bottom)
            continue;
        side = shade(v->lut[level], fog * SIDE >> 8);
        crest = k ? side : shade(v->lut[level], fog);
        if (sx < v->pb1 && sx2 > v->pb0) {          /* in the passband's lane: lighter */
            side = scope3d_tint(side);
            crest = scope3d_tint(crest);
        }
        /* the top: the station's mark, a sweep's lit crest, or the surface */
        v->px[top * v->stride + x] = x == mx ? v->marker : crest;
        for (int y = top + 1; y <= bottom; y++)
            v->px[y * v->stride + x] = side;
        horizon[x] = (int16_t)top;
    }
}

/* @a / @b rounded down (@b > 0) */
static int div_floor(int64_t a, int64_t b)
{
    return (int)(a >= 0 ? a / b : -((-a + b - 1) / b));
}

int scope3d_lane(int vfo_x, int lo_hz, int hi_hz, uint32_t span_hz, int w, int *x0, int *x1)
{
    if (lo_hz >= hi_hz || !span_hz || w <= 0)
        return 0;
    /* each edge to the nearest column boundary */
    *x0 = vfo_x + div_floor((int64_t)lo_hz * w + span_hz / 2, span_hz);
    *x1 = vfo_x + div_floor((int64_t)hi_hz * w + span_hz / 2, span_hz);
    if (*x1 <= *x0) {                   /* narrower than a column: the one it is in */
        *x0 = vfo_x + div_floor(((int64_t)lo_hz + hi_hz) * w / 2, span_hz);
        *x1 = *x0 + 1;
    }
    return 1;
}

void scope3d_draw(const struct scope3d *d, uint16_t *px, int stride, int w, int h,
                  const uint16_t *lut, uint16_t bg, int marker_x, uint16_t marker)
{
    struct scope3d_marks m = { marker_x, marker, 0, 0, 0, 0 };

    scope3d_draw_marks(d, px, stride, w, h, lut, bg, &m);
}

void scope3d_draw_marks(const struct scope3d *d, uint16_t *px, int stride, int w, int h,
                        const uint16_t *lut, uint16_t bg, const struct scope3d_marks *m)
{
    static int16_t horizon[S3D_MAXW];   /* each column's highest row drawn */
    static int16_t cmap[S3D_MAXW + 1], cmap_w;
    struct view v;
    int zb = Z0 + ZSPAN, back, n = d->count, last = S3D_LINES > 1 ? S3D_LINES - 1 : 1;

    if (w > S3D_MAXW)
        w = S3D_MAXW;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            px[y * stride + x] = bg;
    if (w <= 0 || h < 4)
        return;
    for (int x = 0; x < w; x++)
        horizon[x] = (int16_t)h;
    if (cmap_w != w) {                  /* the sweep column of each window column, once */
        for (int s = 0; s <= w; s++)
            cmap[s] = (int16_t)(s * S3D_COLS / w);
        cmap_w = (int16_t)w;
    }
    v.cmap = cmap;
    v.px = px, v.stride = stride, v.w = w, v.cx = w / 2, v.lut = lut;
    v.front = h - 1, v.amp = amp_of(h), v.marker_x = m->vfo_x, v.marker = m->vfo;
    v.pb0 = m->pb_x0, v.pb1 = m->pb_x1;
    /* the back sweep's base: just low enough for its full-scale peak to
     * fit; then the vanishing row that puts it there */
    back = v.amp * Z0 / zb + 1;
    v.vy = (back * zb - v.front * Z0) / (zb - Z0);

    /* front to back: each sweep, then the rows between it and the next
     * one back, so the surface has no gaps and a steady signal is one
     * ridge with a straight top rather than a row of separate spikes */
    for (int i = 0; i < n; i++) {
        const uint8_t *a = d->line[(d->newest - i + S3D_LINES) % S3D_LINES];
        const uint8_t *b = i + 1 < n ? d->line[(d->newest - i - 1 + S3D_LINES) % S3D_LINES] : a;
        int z = Z0 + ZSPAN * i / last, z2 = Z0 + ZSPAN * (i + 1) / last;
        int base = v.vy + (v.front - v.vy) * Z0 / z, base2 = v.vy + (v.front - v.vy) * Z0 / z2;
        int fog = 256 - FOG * i / last, fog2 = 256 - FOG * (i + 1) / last;
        int K = i + 1 < n && base - base2 > 1 ? base - base2 : 1;      /* the rows to the next */

        for (int k = 0; k < K; k++)
            strip(&v, horizon, z + (z2 - z) * k / K, a, b, k, K, fog + (fog2 - fog) * k / K);
    }

    /* the peak trace over the front where it stands out of the noise,
     * joined column to column */
    if (m->peak_min > 0 && n) {
        int prev = -1;

        for (int x = 0; x < w; x++) {
            int l = d->peak[cmap[x]], y = v.front - l * v.amp / 255;
            int y0 = prev < 0 || prev > y ? y : prev, y1 = prev > y ? prev : y;

            if (l < m->peak_min) {
                prev = -1;
                continue;
            }

            for (int yy = y0; yy <= y1; yy++)
                px[yy * stride + x] = m->peak_c;
            prev = y;
        }
    }
}
