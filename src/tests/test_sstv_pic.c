/* sstv_pic.c: 16 to 12 kHz, the BMP written and read back, scaling, names,
 * the level */
#include "host.h"
#include "../app/sstv_pic.c"

/* sin without libm, as test_dig_half.c */
static double sine(double a)
{
    const double pi = 3.14159265358979323846;
    double t, s = 0, term;

    a -= (long)(a / (2 * pi)) * 2 * pi;
    if (a > pi)
        a -= 2 * pi;
    if (a < -pi)
        a += 2 * pi;
    term = a;
    for (int n = 1; n < 30; n++) {
        s += term;
        t = -a * a / ((2 * n) * (2 * n + 1));
        term *= t;
    }
    return s;
}

/* a second of a tone of @hz through the resampler: its power out over its
 * power in, in thousandths, once the filter is full; the outputs' count in
 * *@outs, their sign changes in *@cross */
static int through(double hz, double amp, int *outs, int *cross)
{
    struct sstv_rs r;
    int16_t y, last = 0;
    double sum = 0;
    int n = 0;

    sstv_rs_reset(&r);
    *outs = *cross = 0;
    for (int i = 0; i < 16000; i++) {
        int16_t x = (int16_t)(amp * sine(2 * 3.14159265358979323846 * hz * i / 16000.0));

        if (sstv_rs_put(&r, x, &y)) {
            ++*outs;
            if (i > 4 * SSTV_RS_TAPS) {
                sum += (double)y * y;
                n++;
                if ((y < 0) != (last < 0))
                    ++*cross;
            }
            last = y;
        }
    }
    return (int)(sum / n * 1000 / (amp * amp / 2) + 0.5);
}

static void resampler(void)
{
    struct sstv_rs r;
    int16_t y = 0;
    int n, c, a;

    /* SSTV's band: 1100 (sync 1200) to 2300 Hz, kept, at the same pitch */
    a = through(1500, 10000, &n, &c);
    CHECK_EQ(n, 12000);                 /* 3 of every 4 */
    CHECK(a > 990 && a < 1010);         /* within 0.05 dB */
    CHECK(c > 2980 && c <= 3000);       /* 1500 Hz: 3000 sign changes a second (less the first 4 ms) */
    a = through(1200, 10000, &n, &c);
    CHECK(a > 990 && a < 1010);
    a = through(2300, 20000, &n, &c);
    CHECK(a > 990 && a < 1010);
    CHECK(c > 4570 && c <= 4600);
    a = through(3000, 10000, &n, &c);
    CHECK(a > 980 && a < 1010);
    /* above 6 kHz folds back (to 12 kHz less it): well down by 8 kHz */
    CHECK(through(7900, 10000, &n, &c) < 1);            /* 30 dB and more */
    CHECK(through(7000, 10000, &n, &c) < 10);           /* 20 dB and more */
    /* DC, full scale either way, without wrapping round */
    sstv_rs_reset(&r);
    for (int i = 0; i < 200; i++)
        sstv_rs_put(&r, 32767, &y);
    CHECK(y >= 32760);
    for (int i = 0; i < 200; i++)
        sstv_rs_put(&r, -32768, &y);
    CHECK(y <= -32760);
    /* an impulse: every 4th tap of the 48 (the response is 0 at 12 and
     * 24 kHz, so each quarter sums alike): a quarter of their sum, 3 */
    sstv_rs_reset(&r);
    n = 0;
    c = 0;
    for (int i = 0; i < 4 * SSTV_RS_TAPS; i++)
        if (sstv_rs_put(&r, i == 0 ? 16384 : 0, &y)) {
            n += y;
            c++;
        }
    CHECK_EQ(c, 3 * SSTV_RS_TAPS);
    CHECK(n > 12288 - 30 && n < 12288 + 30);
}

static uint8_t pic[SSTV_BMP_BYTES] __attribute__((aligned(4)));
static uint8_t back[SSTV_BMP_BYTES] __attribute__((aligned(4)));
static uint8_t other[65536];

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* @len bytes of @f through the reader @step at a time */
static int feed(const uint8_t *f, uint32_t len, uint32_t step, uint8_t *to)
{
    static struct sstv_rd r;
    int s = SSTV_RD_MORE;

    sstv_rd_init(&r);
    for (uint32_t at = 0; at < len; at += step)
        s = sstv_rd_feed(&r, f + at, len - at < step ? len - at : step, to);
    return s;
}

static void bmp(void)
{
    uint8_t rgb[3 * SSTV_W];
    uint16_t line[SSTV_W];
    int same;

    /* the header, as sstv_pic.h has it */
    sstv_bmp_blank(pic);
    CHECK(pic[0] == 'B' && pic[1] == 'M');
    CHECK_EQ(le32(pic + 2), 163908);
    CHECK_EQ(SSTV_BMP_BYTES, 163908);
    CHECK_EQ(le32(pic + 10), 68);
    CHECK_EQ(le32(pic + 14), 40);
    CHECK_EQ(le32(pic + 18), 320);
    CHECK_EQ((int32_t)le32(pic + 22), -256);
    CHECK_EQ(pic[26] | pic[27] << 8, 1);
    CHECK_EQ(pic[28] | pic[29] << 8, 16);
    CHECK_EQ(le32(pic + 30), 3);
    CHECK_EQ(le32(pic + 34), 163840);
    CHECK_EQ(le32(pic + 54), 0xF800);
    CHECK_EQ(le32(pic + 58), 0x07E0);
    CHECK_EQ(le32(pic + 62), 0x001F);
    CHECK_EQ(pic[66] | pic[67], 0);
    CHECK_EQ(pic[SSTV_BMP_BYTES - 1], 0);
    CHECK_EQ((uint8_t *)sstv_row(pic, 1) - pic, 68 + 640);

    /* the decoder's R, G, B line to RGB565, little-endian in the file */
    for (int x = 0; x < SSTV_W; x++) {
        rgb[3 * x] = (uint8_t)x;
        rgb[3 * x + 1] = (uint8_t)(255 - x);
        rgb[3 * x + 2] = (uint8_t)(x * 7);
    }
    sstv_line_565(rgb, line, SSTV_W);
    CHECK_EQ(line[0], sstv_565(0, 255, 0));
    CHECK_EQ(sstv_565(255, 255, 255), 0xFFFF);
    CHECK_EQ(sstv_565(255, 0, 0), 0xF800);
    CHECK_EQ(sstv_565(0, 255, 0), 0x07E0);
    CHECK_EQ(sstv_565(0, 0, 255), 0x001F);
    CHECK_EQ(sstv_565(0x87, 0x45, 0x23), (0x80 << 8) | (0x44 << 3) | (0x23 >> 3));
    sstv_line_565(rgb, sstv_row(pic, 3), SSTV_W);
    CHECK_EQ(pic[68 + 3 * 640 + 2 * 17], sstv_565(17, 238, 119) & 0xFF);
    CHECK_EQ(pic[68 + 3 * 640 + 2 * 17 + 1], sstv_565(17, 238, 119) >> 8);

    /* our own file back, whatever the pieces' size */
    for (int y = 0; y < SSTV_H; y++)
        for (int x = 0; x < SSTV_W; x++)
            sstv_row(pic, y)[x] = (uint16_t)(y * 331 + x * 7);
    for (int k = 0; k < 4; k++) {
        static const uint32_t step[4] = { 1, 7, 509, 512 };

        memset(back, 0xAA, sizeof back);
        CHECK_EQ(feed(pic, SSTV_BMP_BYTES, step[k], back), SSTV_RD_DONE);
        same = !memcmp(back + SSTV_BMP_OFF, pic + SSTV_BMP_OFF, SSTV_BMP_BYTES - SSTV_BMP_OFF);
        CHECK(same);
        CHECK_EQ(back[0], 0xAA);        /* the header's bytes not touched */
    }
    /* cut short: not done */
    CHECK_EQ(feed(pic, SSTV_BMP_BYTES - 1, 512, back), SSTV_RD_MORE);
}

/* a 24-bit file, bottom row first, @w x @h, pixel (x, y) = R x, G y, B 99 */
static uint32_t make24(int w, int h)
{
    uint32_t stride = ((uint32_t)w * 3 + 3) & ~3u, size = 54 + stride * (uint32_t)h;

    memset(other, 0, sizeof other);
    other[0] = 'B';
    other[1] = 'M';
    put32(other + 2, size);
    put32(other + 10, 54);
    put32(other + 14, 40);
    put32(other + 18, (uint32_t)w);
    put32(other + 22, (uint32_t)h);
    put16(other + 26, 1);
    put16(other + 28, 24);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t *p = other + 54 + (uint32_t)(h - 1 - y) * stride + (uint32_t)x * 3;

            p[0] = 99;
            p[1] = (uint8_t)y;
            p[2] = (uint8_t)x;
        }
    return size;
}

static void others(void)
{
    uint32_t n;
    int d0, sum, ok;

    /* the rows: 256 onto 192, every destination row once, in order */
    sum = 0;
    ok = 1;
    for (int sy = 0, next = 0; sy < 256; sy++) {
        int k = sstv_rows(sy, 256, 192, &d0);

        ok &= k == 0 || d0 == next;
        ok &= k <= 1;
        next += k;
        sum += k;
        for (int i = 0; i < k; i++)
            ok &= (d0 + i) * 256 / 192 == sy;
    }
    CHECK(ok);
    CHECK_EQ(sum, 192);
    /* 128 onto 256: two each */
    CHECK_EQ(sstv_rows(0, 128, 256, &d0), 2);
    CHECK_EQ(d0, 0);
    CHECK_EQ(sstv_rows(127, 128, 256, &d0), 2);
    CHECK_EQ(d0, 254);
    CHECK_EQ(sstv_rows(2, 3, 256, &d0), 85);    /* 171..255 */
    CHECK_EQ(d0, 171);

    /* 24 bits, bottom first, half size: doubled each way */
    n = make24(160, 128);
    memset(back, 0, sizeof back);
    CHECK_EQ(feed(other, n, 100, back), SSTV_RD_DONE);
    CHECK_EQ(sstv_row(back, 0)[0], sstv_565(0, 0, 99));
    CHECK_EQ(sstv_row(back, 255)[319], sstv_565(159, 127, 99));
    CHECK_EQ(sstv_row(back, 101)[77], sstv_565(38, 50, 99));
    /* 3 x 2, each row padded to 12 bytes, the pixels from byte 54 (inside
     * the 66 the header is read in) */
    n = make24(3, 2);
    CHECK_EQ(n, 54 + 24);
    memset(back, 0, sizeof back);
    CHECK_EQ(feed(other, n, 5, back), SSTV_RD_DONE);
    CHECK_EQ(sstv_row(back, 0)[0], sstv_565(0, 0, 99));
    CHECK_EQ(sstv_row(back, 127)[319], sstv_565(2, 0, 99));
    CHECK_EQ(sstv_row(back, 128)[107], sstv_565(1, 1, 99));
    CHECK_EQ(sstv_row(back, 255)[106], sstv_565(0, 1, 99));

    /* 16 bits 5-5-5 (no masks), top first, 320 x 256 */
    memset(other, 0, sizeof other);
    other[0] = 'B';
    other[1] = 'M';
    put32(other + 10, 54);
    put32(other + 14, 40);
    put32(other + 18, 2);
    put32(other + 22, (uint32_t)-1);
    put16(other + 26, 1);
    put16(other + 28, 16);
    put16(other + 54, 0x7FFF);          /* white */
    put16(other + 56, (0x10 << 10) | (0x11 << 5) | 0x05);
    memset(back, 0, sizeof back);
    CHECK_EQ(feed(other, SSTV_RD_HEAD, 3, back), SSTV_RD_DONE);    /* the header is read in 66 bytes */
    CHECK_EQ(sstv_row(back, 200)[0], 0xFFFF);
    CHECK_EQ(sstv_row(back, 0)[160], (0x10 << 11) | (0x23 << 5) | 0x05);

    /* refused */
    n = make24(4, 4);
    other[0] = 'X';
    CHECK_EQ(feed(other, n, 64, back), SSTV_RD_BAD);
    n = make24(4, 4);
    put16(other + 28, 8);               /* a palette */
    CHECK_EQ(feed(other, n, 64, back), SSTV_RD_BAD);
    n = make24(4, 4);
    put32(other + 30, 1);               /* RLE */
    CHECK_EQ(feed(other, n, 64, back), SSTV_RD_BAD);
    n = make24(4, 4);
    put32(other + 18, SSTV_RD_W_MAX + 1);
    CHECK_EQ(feed(other, n, 64, back), SSTV_RD_BAD);
    n = make24(4, 4);
    put32(other + 18, 0);
    CHECK_EQ(feed(other, n, 64, back), SSTV_RD_BAD);
    sstv_bmp_header(other);
    put32(other + 58, 0x0FE0);          /* masks not 5-6-5 nor 5-5-5 */
    CHECK_EQ(feed(other, 70, 64, back), SSTV_RD_BAD);
}

/* the start screen's case: a picture of another size, at another place
 * in its buffer (sstv_rd_init_to), and its size known once the header is in */
static uint8_t screen[2 + 480 * 272 * 2] __attribute__((aligned(4)));

static void other_size(void)
{
    static struct sstv_rd r;
    uint32_t n = make24(60, 34);        /* an eighth of 480 x 272 each way */
    int ok = 1;

    memset(screen, 0xAA, sizeof screen);
    sstv_rd_init_to(&r, 480, 272, 2);
    CHECK_EQ(sstv_rd_size_is(&r, 60, 34), -1);           /* nothing read yet */
    CHECK_EQ(sstv_rd_feed(&r, other, 70, screen), SSTV_RD_MORE);
    CHECK_EQ(sstv_rd_size_is(&r, 60, 34), 1);
    CHECK_EQ(sstv_rd_size_is(&r, 480, 272), 0);
    CHECK_EQ(sstv_rd_feed(&r, other + 70, n - 70, screen), SSTV_RD_DONE);
    CHECK(screen[0] == 0xAA && screen[1] == 0xAA);          /* nothing before @off */
    for (int y = 0; y < 272; y++)
        for (int x = 0; x < 480; x++) {
            const uint8_t *p = screen + 2 + ((uint32_t)y * 480 + (uint32_t)x) * 2;

            ok &= (p[0] | p[1] << 8) == sstv_565(x / 8, y / 8, 99);
        }
    CHECK(ok);

    /* 480 x 272 itself, 16-bit 5-6-5 top first (as tools/png2bmp.py
     * writes the start screen): every pixel as it is */
    {
        static uint8_t f[68 + 480 * 272 * 2];

        sstv_bmp_header(f);
        put32(f + 2, sizeof f);
        put32(f + 18, 480);
        put32(f + 22, (uint32_t)-272);
        put32(f + 34, 480 * 272 * 2);
        for (uint32_t i = 0; i < 480 * 272; i++)
            put16(f + 68 + 2 * i, (uint16_t)(i * 2654435761u >> 16));
        memset(screen, 0, sizeof screen);
        sstv_rd_init_to(&r, 480, 272, 0);
        CHECK_EQ(sstv_rd_feed(&r, f, sizeof f, screen), SSTV_RD_DONE);
        CHECK_EQ(sstv_rd_size_is(&r, 480, 272), 1);
        CHECK(!memcmp(screen, f + 68, 480 * 272 * 2));
    }
    /* wider than the reader takes: refused, size not known */
    n = make24(4, 4);
    put32(other + 18, SSTV_RD_W_MAX + 1);
    sstv_rd_init_to(&r, 480, 272, 0);
    CHECK_EQ(sstv_rd_feed(&r, other, n, screen), SSTV_RD_BAD);
    CHECK_EQ(sstv_rd_size_is(&r, SSTV_RD_W_MAX + 1, 4), -1);
}

static void names(void)
{
    char t[13];

    sstv_name(t, 1);
    CHECK_STR(t, "SSTV0001.BMP");
    sstv_name(t, 9999);
    CHECK_STR(t, "SSTV9999.BMP");
    CHECK_EQ(sstv_number("SSTV0001.BMP"), 1);
    CHECK_EQ(sstv_number("sstv0042.bmp"), 42);
    CHECK_EQ(sstv_number("SSTV9999.BMP"), 9999);
    CHECK_EQ(sstv_number("SSTV042.BMP"), -1);
    CHECK_EQ(sstv_number("SSTV00A1.BMP"), -1);
    CHECK_EQ(sstv_number("SSTV0001.JPG"), -1);
    CHECK_EQ(sstv_number("SSTV0001.BMPX"), -1);
    CHECK_EQ(sstv_number("RAW00001.BIN"), -1);
    CHECK_EQ(sstv_number(""), -1);
}

static void level(void)
{
    int d;

    CHECK_EQ(sstv_db10(0), -990);
    CHECK_EQ(sstv_db10(1u << 30), 0);   /* full scale, a square wave */
    CHECK_EQ(sstv_db10(0xFFFFFFFFu), 0);
    d = sstv_db10(1u << 29);            /* a full-scale sine: -3.0 */
    CHECK(d >= -31 && d <= -29);
    d = sstv_db10(1u << 20);            /* 2^-10: -30.1 */
    CHECK(d >= -302 && d <= -300);
    d = sstv_db10(10737418);            /* 2^30 / 100: -20.0 */
    CHECK(d >= -201 && d <= -199);
    d = sstv_db10(3);                   /* small values: 10 log10(3 / 2^30) = -85.54 */
    CHECK(d >= -856 && d <= -854);
    CHECK_EQ(sstv_db10(1), -903);
}

/* the last source column and row drawn at @scale: inside a box @bw x @bh */
static int inside(int w, int h, int scale, int bw, int bh)
{
    return (w - 1) * scale / 256 < bw && (h - 1) * scale / 256 < bh;
}

/* the SSTV page's picture (320 x 256) in its 240 x 192 box: scaled down,
 * whole, not drawn 1:1 and cut (the 2026-12-16 bug: two of the eight colour
 * bars off the right) */
static void fit(void)
{
    struct sstv_fit f;

    sstv_fit_box(SSTV_W, SSTV_H, 240, 192, &f);
    CHECK_EQ(f.scale, 192);
    CHECK_EQ(f.w, 240);
    CHECK_EQ(f.h, 192);
    CHECK(inside(SSTV_W, SSTV_H, f.scale, 240, 192));
    CHECK(!inside(SSTV_W, SSTV_H, 256, 240, 192));      /* 1:1 does not fit: the bug */
    /* the eighth colour bar's columns (280..319) all land in the box */
    CHECK(280 * f.scale / 256 >= 200 && 319 * f.scale / 256 < 240);
    /* a box of another shape: the shape kept, the narrower side filled */
    sstv_fit_box(SSTV_W, SSTV_H, 240, 240, &f);
    CHECK_EQ(f.w, 240);
    CHECK_EQ(f.h, 192);
    sstv_fit_box(SSTV_W, SSTV_H, 400, 128, &f);
    CHECK_EQ(f.scale, 128);
    CHECK_EQ(f.w, 160);
    CHECK_EQ(f.h, 128);
    CHECK(inside(SSTV_W, SSTV_H, f.scale, 400, 128));
    /* odd sizes: still inside, and as big as it can be */
    for (int bw = 50; bw <= 500; bw += 7)
        for (int bh = 40; bh <= 300; bh += 11) {
            sstv_fit_box(SSTV_W, SSTV_H, bw, bh, &f);
            CHECK(f.w <= bw && f.h <= bh && inside(SSTV_W, SSTV_H, f.scale, bw, bh));
            CHECK(SSTV_W * (f.scale + 1) > bw * 256 || SSTV_H * (f.scale + 1) > bh * 256);
            CHECK(f.w == SSTV_W * f.scale / 256 && f.h == SSTV_H * f.scale / 256);
        }
}

int main(void)
{
    fit();
    resampler();
    bmp();
    others();
    other_size();
    names();
    level();
    return check_done("test_sstv_pic");
}
