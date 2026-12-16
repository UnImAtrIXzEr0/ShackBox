/* scope3d.c: the scope's 3D view, by its pixels. With S3D_PNG=dir in the
 * environment it also writes the pictures as PPM files, to look at. */
#include "host.h"
#include "../ui/scope3d.c"

#include <stdio.h>
#include <stdlib.h>

#define W 480
#define H 140
#define BG 0x0001
#define MARK 0xFFFF

static uint16_t px[W * H];
static uint16_t lut[256];
static struct scope3d d;

static uint16_t at(int x, int y)
{
    return px[y * W + x];
}

static void flat(int level)
{
    uint8_t l[475];

    for (int i = 0; i < 475; i++)
        l[i] = (uint8_t)level;
    scope3d_push(&d, l, 475);
}

static void draw(int marker_x)
{
    scope3d_draw(&d, px, W, W, H, lut, BG, marker_x, MARK);
}

/* the top row of column @x that is not background; H: none */
static int top_of(int x)
{
    for (int y = 0; y < H; y++)
        if (at(x, y) != BG)
            return y;
    return H;
}

static void save_h(const char *name, int h)
{
    const char *dir = getenv("S3D_PNG");
    char path[512];
    FILE *f;

    if (!dir)
        return;
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    if (!(f = fopen(path, "wb")))
        return;
    fprintf(f, "P6\n%d %d\n255\n", W, h);
    for (int i = 0; i < W * h; i++) {
        unsigned c = px[i];

        fputc((c >> 11) << 3, f), fputc((c >> 5 & 0x3F) << 2, f), fputc((c & 0x1F) << 3, f);
    }
    fclose(f);
}

/* a band of noise with a few stations, one drifting with time @t */
static void band_raw(int t, unsigned *seed, uint8_t *l)
{
    for (int i = 0; i < 475; i++) {
        int v;

        *seed = *seed * 1103515245u + 12345u;
        v = 40 + (int)(*seed >> 16 & 31);
        if (i > 100 && i < 104)
            v = 230;                                    /* a carrier */
        if (i > 200 + t / 4 && i < 232 + t / 4)
            v = 150 + (int)(*seed >> 20 & 15);          /* a drifting signal */
        if (i > 330 && i < 345 && t % 12 < 6)
            v = 190;                                    /* one that keys on and off */
        if (i > 400 && i < 405)
            v += 20;                                    /* a weak one, about 5 dB up */
        l[i] = (uint8_t)v;
    }
}

static void band(int t, unsigned *seed)
{
    uint8_t l[475];

    band_raw(t, seed, l);
    scope3d_push(&d, l, 475);
}

/* The receive passband's lane: its columns, then its pixels */
static void lane(void)
{
    struct scope3d_marks m = { -1, MARK, 0, 0, 0, 0 };
    uint16_t keep[256];
    int x0 = -1, x1 = -1;

    /* USB 300 .. 2700 Hz, 50 kHz across 480, the station at 240: each edge
     * to the nearest column (2.9 -> 3, 25.9 -> 26) */
    CHECK(scope3d_lane(240, 300, 2700, 50000, W, &x0, &x1));
    CHECK_EQ(x0, 243);
    CHECK_EQ(x1, 266);
    /* LSB: below the station */
    CHECK(scope3d_lane(240, -2700, -300, 50000, W, &x0, &x1));
    CHECK_EQ(x0, 214);
    CHECK_EQ(x1, 237);
    /* CW 250 Hz in 500 kHz: under a column, still one */
    CHECK(scope3d_lane(240, -125, 125, 500000, W, &x0, &x1));
    CHECK_EQ(x0, 240);
    CHECK_EQ(x1, 241);
    /* the station off the window: the lane where it would be */
    CHECK(scope3d_lane(-100, 300, 2700, 50000, W, &x0, &x1));
    CHECK_EQ(x0, -97);
    /* none */
    CHECK(!scope3d_lane(240, 0, 0, 50000, W, &x0, &x1));
    CHECK(!scope3d_lane(240, 300, 2700, 0, W, &x0, &x1));

    /* the pixels: a black surface (every level black), so the lane is
     * exactly what is tinted */
    for (int i = 0; i < 256; i++)
        keep[i] = lut[i], lut[i] = 0;
    scope3d_clear(&d);
    for (int i = 0; i < S3D_LINES; i++)
        flat(5);
    m.pb_x0 = 200, m.pb_x1 = 220;
    scope3d_draw_marks(&d, px, W, W, H, lut, BG, &m);
    CHECK_EQ(at(210, H - 1), scope3d_tint(0));          /* the front: in it */
    CHECK_EQ(at(199, H - 1), 0);                        /* beside it: not */
    CHECK_EQ(at(220, H - 1), 0);
    /* at the back narrower and nearer the middle: the back's top row has
     * it at 240 + (200..220 - 240) / 3, not at 210 */
    {
        int y = top_of(W / 2);

        CHECK_EQ(at(210, y), 0);
        CHECK_EQ(at(229, y), scope3d_tint(0));
        CHECK_EQ(at(232, y), scope3d_tint(0));
        CHECK_EQ(at(235, y), 0);
    }
    /* a lane a column wide: at least a pixel in every row of the surface */
    m.pb_x0 = 100, m.pb_x1 = 101;
    scope3d_draw_marks(&d, px, W, W, H, lut, BG, &m);
    {
        int rows = 0, lit = 0;

        for (int y = top_of(W / 2); y < H; y++) {
            int n = 0;

            for (int x = 0; x < W; x++)
                n += at(x, y) == scope3d_tint(0);
            rows++;
            lit += n > 0;
        }
        CHECK(rows > 10);
        CHECK_EQ(lit, rows);
    }
    /* the station's line over the lane */
    m.vfo_x = 210, m.pb_x0 = 200, m.pb_x1 = 220;
    scope3d_draw_marks(&d, px, W, W, H, lut, BG, &m);
    CHECK_EQ(at(210, scope3d_front_y(H, 5)), MARK);
    /* none: as scope3d_draw */
    m.vfo_x = -1, m.pb_x0 = m.pb_x1 = 0;
    scope3d_draw_marks(&d, px, W, W, H, lut, BG, &m);
    CHECK_EQ(at(210, H - 1), 0);
    for (int i = 0; i < 256; i++)
        lut[i] = keep[i];
}

/* The auto look: the floor, the levels over it, its colours */
static void auto_floor(void)
{
    uint8_t l[475];
    uint16_t dark[256];
    int f;

    /* the percentile: 0..99 in any order, 20 % at or under 20 */
    for (int i = 0; i < 100; i++)
        l[i] = (uint8_t)(i * 37 % 100);
    CHECK_EQ(scope3d_percentile(l, 100, 20), 20);
    CHECK_EQ(scope3d_percentile(l, 100, 0), 0);
    CHECK_EQ(scope3d_percentile(l, 100, 100), 255);     /* past the last: the top */
    CHECK_EQ(scope3d_percentile(l, 0, 20), 0);
    /* noise at 60 with a fifth of the band full of strong stations: the
     * floor stays the noise's */
    for (int i = 0; i < 475; i++)
        l[i] = (uint8_t)(i % 5 == 0 ? 220 : 60 + i % 3);
    CHECK_EQ(scope3d_percentile(l, 475, S3D_FLOOR_PCT), 60);

    /* smoothed: the first line as it is, then a jump of the noise from 60
     * to 100 is followed, not at once */
    scope3d_clear(&d);
    CHECK_EQ(d.floor16, -1);
    for (int i = 0; i < 475; i++)
        l[i] = 60;
    CHECK_EQ(scope3d_auto_floor(&d, l, 475), 60);
    for (int i = 0; i < 475; i++)
        l[i] = 100;
    f = scope3d_auto_floor(&d, l, 475);
    CHECK(f > 60 && f < 70);
    for (int k = 0; k < 6 * S3D_FLOOR_LINES; k++)
        f = scope3d_auto_floor(&d, l, 475);
    CHECK(f >= 99 && f <= 100);

    /* the levels over it: the floor at S3D_FLOOR_BASE, under it 0, clipped */
    CHECK_EQ(scope3d_auto_level(100, 100), S3D_FLOOR_BASE);
    CHECK_EQ(scope3d_auto_level(130, 100), S3D_FLOOR_BASE + 30);
    CHECK_EQ(scope3d_auto_level(10, 100), 0);
    CHECK_EQ(scope3d_auto_level(255, 0), 255);

    /* the colours: a sixth at the floor, rising, whole 11 dB over it */
    scope3d_auto_lut(lut, dark);
    CHECK_EQ(dark[0], shade(lut[0], 40));
    CHECK_EQ(dark[S3D_FLOOR_BASE], shade(lut[S3D_FLOOR_BASE], 40));
    CHECK_EQ(dark[S3D_FLOOR_BASE + 24], shade(lut[S3D_FLOOR_BASE + 24], 40 + 216 / 2));
    CHECK_EQ(dark[S3D_FLOOR_BASE + 48], lut[S3D_FLOOR_BASE + 48]);
    CHECK_EQ(dark[255], lut[255]);
}

/* The front's peak trace: held, then sinking; drawn over the front */
static void peak_trace(void)
{
    uint8_t l[S3D_COLS] = { 0 };
    struct scope3d_marks m = { -1, MARK, 0, 0, 1, 0xFFE0 };
    int c = 60, x = c * W / S3D_COLS;

    scope3d_clear(&d);
    l[c] = 200;
    scope3d_push(&d, l, S3D_COLS);
    CHECK_EQ(d.peak[c], 200);
    l[c] = 0;
    for (int k = 0; k < S3D_PEAK_HOLD; k++)
        scope3d_push(&d, l, S3D_COLS);
    CHECK_EQ(d.peak[c], 200);                           /* held about a second */
    scope3d_push(&d, l, S3D_COLS);
    CHECK_EQ(d.peak[c], 200 - S3D_PEAK_DECAY);          /* then sinking */
    scope3d_push(&d, l, S3D_COLS);
    CHECK_EQ(d.peak[c], 200 - 2 * S3D_PEAK_DECAY);
    l[c] = 150;                                         /* not under the line now */
    for (int k = 0; k < 40; k++)
        scope3d_push(&d, l, S3D_COLS);
    CHECK_EQ(d.peak[c], 150);
    CHECK_EQ(d.peak[c + 1], 0);

    /* drawn: over the front at its level, joined down to its neighbours */
    for (int i = 0; i < S3D_COLS; i++)                  /* the rest at 10 */
        l[i] = i == c ? 0 : 10;
    scope3d_push(&d, l, S3D_COLS);
    scope3d_draw_marks(&d, px, W, W, H, lut, BG, &m);
    CHECK_EQ(at(x, scope3d_front_y(H, 150)), 0xFFE0);
    CHECK_EQ(at(x, scope3d_front_y(H, 80)), 0xFFE0);     /* the join from the left */
    CHECK_EQ(at(x + 20, scope3d_front_y(H, 10)), 0xFFE0);
    /* only where it reaches peak_min: the station's peak, not the rest */
    m.peak_min = 100;
    scope3d_draw_marks(&d, px, W, W, H, lut, BG, &m);
    CHECK_EQ(at(x, scope3d_front_y(H, 150)), 0xFFE0);
    CHECK(at(x, scope3d_front_y(H, 80)) != 0xFFE0);
    CHECK(at(x + 20, scope3d_front_y(H, 10)) != 0xFFE0);
    /* none: no yellow anywhere */
    m.peak_min = 0;
    scope3d_draw_marks(&d, px, W, W, H, lut, BG, &m);
    {
        int n = 0;

        for (int i = 0; i < W * H; i++)
            n += px[i] == 0xFFE0;
        CHECK_EQ(n, 0);
    }
    /* cleared with the sweeps */
    scope3d_clear(&d);
    CHECK_EQ(d.peak[c], 0);
}

/* Tuning in CENTER: the history moves with the window */
static void shift(void)
{
    uint8_t l[S3D_COLS] = { 0 };
    int64_t rest = 0;
    int n = 0;

    /* Hz to columns: 50 kHz over 240, 208.3 Hz a column; 10 Hz steps add
     * up, either way, and nothing is lost */
    CHECK_EQ(scope3d_shift_cols(&rest, 1000, 50000), 4);    /* 4.8 */
    for (int k = 0; k < 20; k++)
        n += scope3d_shift_cols(&rest, 10, 50000);
    CHECK_EQ(n, 1);                                         /* 4.8 + 0.96 */
    n += 4;
    for (int k = 0; k < 120; k++)
        n += scope3d_shift_cols(&rest, -10, 50000);         /* back 1200 Hz */
    CHECK_EQ(n, 0);                                         /* where it started */
    CHECK_EQ(rest, 0);
    rest = 0;
    CHECK_EQ(scope3d_shift_cols(&rest, 50000, 50000), S3D_COLS);
    CHECK_EQ(scope3d_shift_cols(&rest, 3000000, 50000), S3D_COLS);     /* far: kept in range */
    CHECK_EQ(scope3d_shift_cols(&rest, 100, 0), 0);
    rest = 0;
    {
        int sum = 0;                    /* a whole span in 7 Hz steps: 240 columns, no more */

        for (int k = 0; k < 50000 / 7; k++)
            sum += scope3d_shift_cols(&rest, 7, 50000);
        CHECK(sum == S3D_COLS - 1 || sum == S3D_COLS);
    }

    /* a station at column 100 in every sweep; the window up 10 columns:
     * it is at 90 in every sweep, the right edge is new (0) */
    scope3d_clear(&d);
    l[100] = 200;
    l[S3D_COLS - 1] = 50;
    for (int i = 0; i < 5; i++)
        scope3d_push(&d, l, S3D_COLS);
    scope3d_shift(&d, 10);
    for (int i = 0; i < 5; i++) {
        const uint8_t *r = d.line[(d.newest - i + S3D_LINES) % S3D_LINES];

        CHECK_EQ(r[90], 200);
        CHECK_EQ(r[100], 0);
        CHECK_EQ(r[S3D_COLS - 11], 50);
        CHECK_EQ(r[S3D_COLS - 1], 0);
    }
    CHECK_EQ(d.peak[90], 200);                          /* the trace too */
    CHECK_EQ(d.peak[100], 0);
    CHECK_EQ(d.count, 5);
    /* down 30: from 90 to 120, the left edge new */
    l[0] = 70;
    scope3d_push(&d, l, S3D_COLS);
    scope3d_shift(&d, -30);
    CHECK_EQ(d.line[d.newest][130], 200);               /* the newest had it at 100 */
    CHECK_EQ(d.line[d.newest][30], 70);
    CHECK_EQ(d.line[d.newest][0], 0);
    CHECK_EQ(d.line[(d.newest - 1 + S3D_LINES) % S3D_LINES][120], 200);
    CHECK_EQ(d.line[(d.newest - 1 + S3D_LINES) % S3D_LINES][29], 0);
    /* a ring that has gone round: every kept sweep, none other */
    scope3d_clear(&d);
    for (int i = 0; i < S3D_LINES + 7; i++)
        scope3d_push(&d, l, S3D_COLS);
    scope3d_shift(&d, 1);
    {
        int ok = 1;

        for (int i = 0; i < S3D_LINES; i++)
            ok &= d.line[i][99] == 200 && d.line[i][100] == 0;
        CHECK(ok);
    }
    /* half the width: a new start, the floor kept */
    d.floor16 = 50 * 16;
    scope3d_shift(&d, S3D_COLS / 2);
    CHECK_EQ(d.count, 0);
    CHECK_EQ(d.peak[99], 0);
    CHECK_EQ(d.floor16, 50 * 16);
    scope3d_push(&d, l, S3D_COLS);
    scope3d_shift(&d, -S3D_COLS / 2);
    CHECK_EQ(d.count, 0);
    scope3d_shift(&d, 0);                               /* nothing */
}

int main(void)
{
    unsigned seed = 1;

    /* a colour each level, none the background's or the marker's */
    for (int i = 0; i < 256; i++)
        lut[i] = (uint16_t)(0x0800 + (i << 3) + 2);

    /* a narrow signal: one sample in 475 still reaches its column */
    {
        uint8_t l[475] = { 0 };
        int seen = 0;

        l[300] = 200;
        scope3d_clear(&d);
        scope3d_push(&d, l, 475);
        for (int c = 0; c < S3D_COLS; c++)
            if (d.line[d.newest][c] == 200) {
                seen++;
                CHECK(c * 475 / S3D_COLS <= 300 && 300 < (c + 1) * 475 / S3D_COLS);   /* the one covering it */
            }
        CHECK_EQ(seen, 1);
    }

    /* nothing kept: only the background */
    scope3d_clear(&d);
    draw(W / 2);
    CHECK_EQ(top_of(W / 2), H);
    CHECK_EQ(top_of(0), H);

    /* one flat sweep: the front, across the whole width, at its level */
    flat(100);
    draw(-1);
    CHECK_EQ(top_of(W / 2), scope3d_front_y(H, 100));
    CHECK_EQ(top_of(0), scope3d_front_y(H, 100));
    CHECK_EQ(top_of(W - 1), scope3d_front_y(H, 100));
    CHECK_EQ(at(W / 2, H - 1), shade(lut[100], 256 * SIDE >> 8));       /* its side */
    CHECK_EQ(at(W / 2, scope3d_front_y(H, 100)), lut[100]);              /* its crest */

    /* the newest is in front: after a low sweep and a high one, the
     * bottom row is the high one's */
    scope3d_clear(&d);
    flat(20);
    flat(200);
    draw(-1);
    CHECK_EQ(at(W / 2, H - 1), shade(lut[200], 256 * SIDE >> 8));
    /* and the older (low) one, behind and above it, is hidden */
    {
        int hidden = 1;

        for (int y = 0; y < H; y++)
            if (at(W / 2, y) == shade(lut[20], 256 - FOG / (S3D_LINES - 1)))
                hidden = 0;
        CHECK(hidden);
    }

    /* older sweeps sit higher and narrower: with a low front, the one
     * behind shows above it, and not at the picture's left edge */
    scope3d_clear(&d);
    for (int i = 0; i < S3D_LINES; i++)
        flat(i == S3D_LINES - 1 ? 0 : 255);             /* the newest flat at 0 */
    draw(-1);
    CHECK(top_of(W / 2) < scope3d_front_y(H, 0));
    CHECK(top_of(0) >= scope3d_front_y(H, 0));          /* only the front reaches the edge */

    /* a quiet band (level 5, flat): one solid surface, no background between
     * the sweeps (the radio showed stripes before the sides went down to
     * the sweep in front) */
    scope3d_clear(&d);
    for (int i = 0; i < S3D_LINES; i++)
        flat(5);
    draw(-1);
    for (int x = W / 4; x < 3 * W / 4; x += 7) {
        int gaps = 0;

        for (int y = top_of(x); y < H; y++)
            gaps += at(x, y) == BG;
        CHECK_EQ(gaps, 0);
    }

    /* a steady narrow carrier away from the centre: on the radio it was a
     * row of separate spikes ("telephone poles"), one a sweep, floor between.
     * It must be one ridge: every screen column from the front's carrier
     * to the back's shows the carrier's colour somewhere */
    scope3d_clear(&d);
    {
        uint8_t l[475] = { 0 };
        int x_front = 100 * W / 475, x_back = W / 2 + (x_front - W / 2) * Z0 / (Z0 + ZSPAN);
        int missing = 0;

        l[100] = l[101] = 230;
        for (int i = 0; i < S3D_LINES; i++)
            scope3d_push(&d, l, 475);
        draw(-1);
        for (int x = x_front + 2; x < x_back - 1; x++) {
            int found = 0;

            for (int y = 0; y < H && !found; y++)
                for (int f = 60; f <= 256 && !found; f++)
                    found = at(x, y) == shade(lut[230], f);
            missing += !found;
        }
        CHECK_EQ(missing, 0);
    }

    /* every sweep full scale: the back's peaks still fit under the top */
    scope3d_clear(&d);
    for (int i = 0; i < S3D_LINES; i++)
        flat(255);
    draw(-1);
    for (int x = 0; x < W; x++)
        CHECK_EQ(at(x, 0), BG);
    CHECK(top_of(W / 2) > 0 && top_of(W / 2) < H / 2);

    /* the station: on the front sweep's crest, at its level */
    scope3d_clear(&d);
    for (int i = 0; i < 10; i++)
        flat(i == 9 ? 100 : 0);
    draw(100);
    CHECK_EQ(at(100, scope3d_front_y(H, 100)), MARK);
    CHECK(at(100, H - 1) != MARK);                      /* only the crest */
    /* and back along the surface: older crests that show above it */
    {
        int marks = 0;

        for (int y = 0; y < scope3d_front_y(H, 100); y++)
            for (int x = 100; x < W / 2; x++)
                marks += at(x, y) == MARK;
        CHECK(marks > 0);
    }
    /* hidden behind a tall front: an older crest that is behind the
     * front's side shows no marker */
    scope3d_clear(&d);
    for (int i = 0; i < 10; i++)
        flat(i == 9 ? 255 : 0);
    draw(W / 2);
    {
        int marks = 0;

        for (int y = scope3d_front_y(H, 255) + 1; y < H - 1; y++)
            marks += at(W / 2, y) == MARK;
        CHECK_EQ(marks, 0);
    }

    /* the ring: more sweeps than it keeps, the newest still in front */
    scope3d_clear(&d);
    for (int i = 0; i < S3D_LINES * 3 + 5; i++)
        flat(i % 200);
    CHECK_EQ(d.count, S3D_LINES);
    draw(-1);
    CHECK_EQ(top_of(W / 2) <= scope3d_front_y(H, (S3D_LINES * 3 + 4) % 200), 1);
    CHECK_EQ(at(W / 2, H - 1), shade(lut[(S3D_LINES * 3 + 4) % 200], 256 * SIDE >> 8));

    lane();
    auto_floor();
    peak_trace();
    shift();

    /* a picture to look at: a band with stations, the waterfall's colours */
    {
        static const struct { int at; uint32_t c; } stops[] = {
            { 0, 0x0C1490 }, { 60, 0x1A2CC8 }, { 110, 0x2A56EC }, { 160, 0x40B4F8 },
            { 210, 0xB4F4FF }, { 255, 0xFFFFFF },
        };

        for (int i = 0; i < 256; i++) {
            int k = 0, a;
            uint32_t p, q, c = 0;

            while (stops[k + 1].at < i)
                k++;
            a = (i - stops[k].at) * 255 / (stops[k + 1].at - stops[k].at);
            p = stops[k + 1].c, q = stops[k].c;
            for (int s = 0; s <= 16; s += 8)
                c |= (((p >> s & 0xFF) * (uint32_t)a + (q >> s & 0xFF) * (uint32_t)(255 - a)) / 255) << s;
            lut[i] = (uint16_t)((c >> 16 & 0xF8) << 8 | (c >> 8 & 0xFC) << 3 | (c & 0xFF) >> 3);
        }
        scope3d_clear(&d);
        for (int t = 0; t < 120; t++)
            band(t, &seed);
        scope3d_draw(&d, px, W, W, H, lut, 0, 240, 0xFFFF);
        save_h("band", H);
        /* the main screen's size (54 rows), with USB's 2.4 kHz lane in 50 kHz */
        {
            struct scope3d_marks m = { 240, 0xFFFF, 0, 0, 0, 0 };

            scope3d_lane(240, 300, 2700, 50000, W, &m.pb_x0, &m.pb_x1);
            scope3d_draw_marks(&d, px, W, W, 54, lut, 0, &m);
            save_h("band_lane", 54);
        }
        /* the same with the auto look: over each line's floor, the dark
         * colours, the peak trace (as scope.c does it) */
        {
            struct scope3d_marks m = { 240, 0xFFFF, 0, 0, S3D_FLOOR_BASE + S3D_PEAK_OVER, 0xFEC4 };
            uint16_t dark[256];
            unsigned seed2 = 1;

            scope3d_auto_lut(lut, dark);
            scope3d_lane(240, 300, 2700, 50000, W, &m.pb_x0, &m.pb_x1);
            scope3d_clear(&d);
            for (int t = 0; t < 120; t++) {
                uint8_t raw[475], rel[475];
                int f;

                band_raw(t, &seed2, raw);
                f = scope3d_auto_floor(&d, raw, 475);
                for (int i = 0; i < 475; i++)
                    rel[i] = (uint8_t)scope3d_auto_level(raw[i], f);
                scope3d_push(&d, rel, 475);
            }
            scope3d_draw_marks(&d, px, W, W, 54, dark, 0, &m);
            save_h("band_auto", 54);
            scope3d_draw_marks(&d, px, W, W, H, dark, 0, &m);
            save_h("band_auto_tall", H);
        }
    }

    return check_done("test_scope3d");
}
