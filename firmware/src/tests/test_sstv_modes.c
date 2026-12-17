/* sstv_pd.c's Scottie (S1, S2, DX) and Robot (36, 72) modes, against
 * encoders written here, for the tests only, from JL Barber (N7CXI),
 * "Proposal for SSTV Mode Specifications", Dayton 2000: the header and VIS,
 * the Scottie, Robot 36 and Robot 72 timing sequences, Appendix B's Y, R-Y,
 * B-Y. Every duration and tone below is the paper's, written here again
 * (not taken from sstv_pd.c), so a wrong number there shows. Pictures sent
 * and decoded back, clean, with noise, off tune and with the sender's
 * clock off; through the 16 kHz feed's resampler; Scottie's mid-line sync
 * (red read with its own line) and Robot 36's line pairs (R-Y with the
 * even line, B-Y with the odd); each VIS picking its mode. The PD modes'
 * own tests are tests/test_sstv_pd.c. */
#include <math.h>
#include <stdio.h>
#include "host.h"
#include "../app/sstv_pic.c"
#include "../app/sstv_pd.c"

/* ------------------------------------------------------------ the encoder (tests only) */

struct enc {
    double rate;                        /* samples a second */
    double clock;                       /* the sender's durations times this (1.002: 0.2 % slow) */
    double off;                         /* Hz added to every tone */
    double amp, sigma;                  /* the tone's amplitude, the noise's (Gaussian) */
    double t_end;                       /* where the tones so far end, seconds */
    double phase;
    long n;                             /* samples out */
    uint32_t rng;
    int16_t *out;
    long max;
};

static double gauss(struct enc *e)
{
    double u, v;

    do {
        e->rng = e->rng * 1103515245u + 12345u;
        u = ((e->rng >> 8) + 1) / 16777217.0;
        e->rng = e->rng * 1103515245u + 12345u;
        v = (e->rng >> 8) / 16777216.0;
    } while (u <= 0);
    return sqrt(-2 * log(u)) * cos(2 * M_PI * v);
}

/* @hz for @ms of the sender's time, phase-continuous */
static void tone(struct enc *e, double hz, double ms)
{
    e->t_end += ms / 1000 * e->clock;
    while (e->n < e->max && (double)e->n / e->rate < e->t_end) {
        double s = e->amp * sin(e->phase) + e->sigma * gauss(e);

        e->phase += 2 * M_PI * (hz + e->off) / e->rate;
        if (e->phase > 2 * M_PI)
            e->phase -= 2 * M_PI;
        e->out[e->n++] = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
    }
}

static void quiet(struct enc *e, double ms)
{
    double a = e->amp;

    e->amp = 0;
    tone(e, 0, ms);
    e->amp = a;
}

/* the calibration header and VIS @code (7 bits, LSB first, even parity) */
static void header(struct enc *e, int code)
{
    int ones = 0;

    tone(e, 1900, 300);
    tone(e, 1200, 10);
    tone(e, 1900, 300);
    tone(e, 1200, 30);
    for (int b = 0; b < 7; b++) {
        ones += code >> b & 1;
        tone(e, code >> b & 1 ? 1100 : 1300, 30);
    }
    tone(e, ones & 1 ? 1100 : 1300, 30);
    tone(e, 1200, 30);
}

#define W 320

/* the picture sent: @pattern 0 the test card (colour bars over the top
 * half, a grey ramp under them on the left, a red-blue ramp on the right,
 * a dark diagonal band for slant); 1 rows red and green two at a time
 * (y % 4 < 2 red); 2 pairs of rows (2k, 2k + 1) red, then blue, by turns */
static int pattern;

static void pixel(int x, int y, int h, double *rgb)
{
    static const int bars[8][3] = {
        { 255, 255, 255 }, { 255, 255, 0 }, { 0, 255, 255 }, { 0, 255, 0 },
        { 255, 0, 255 }, { 255, 0, 0 }, { 0, 0, 255 }, { 0, 0, 0 },
    };
    int d = x * h / W - y;

    if (pattern == 1) {
        rgb[0] = y % 4 < 2 ? 255 : 0;
        rgb[1] = 255 - rgb[0];
        rgb[2] = 0;
        return;
    }
    if (pattern == 2) {
        rgb[0] = y / 2 % 2 ? 0 : 255;
        rgb[1] = 0;
        rgb[2] = 255 - rgb[0];
        return;
    }
    if (y < h / 2) {
        const int *c = bars[x * 8 / W];

        rgb[0] = c[0], rgb[1] = c[1], rgb[2] = c[2];
    } else if (x < W / 2) {
        rgb[0] = rgb[1] = rgb[2] = 255.0 * x / (W / 2);
    } else {
        rgb[0] = 255.0 * (y - h / 2) / (h - h / 2);
        rgb[1] = 64;
        rgb[2] = 255 - rgb[0];
    }
    if (d >= 0 && d < h / 16 && y >= h / 2)
        rgb[0] = rgb[1] = rgb[2] = 40;
}

/* Appendix B, RGB to Y, R-Y, B-Y (0..255) */
static void to_yc(const double *c, double *y, double *ry, double *by)
{
    *y = 16.0 + .003906 * (65.738 * c[0] + 129.057 * c[1] + 25.064 * c[2]);
    *ry = 128.0 + .003906 * (112.439 * c[0] - 94.154 * c[1] - 18.285 * c[2]);
    *by = 128.0 + .003906 * (-37.945 * c[0] - 74.494 * c[1] + 112.439 * c[2]);
}

static double hz(double v)
{
    return 1500 + v * 3.1372549;
}

/* the paper's modes, its numbers */
struct pmode {
    int vis;
    const char *name;
    int family, lines, tenths;          /* SSTV_F_*, lines, the paper's transmission time */
    double scan_ms;                     /* Scottie: a colour; Robot: Y */
};

static const struct pmode paper[] = {
    { 60, "Scottie S1", SSTV_F_SCOTTIE, 256, 1096, 138.240 },
    { 56, "Scottie S2", SSTV_F_SCOTTIE, 256, 711, 88.064 },
    { 76, "Scottie DX", SSTV_F_SCOTTIE, 256, 2689, 345.6 },
    { 8, "Robot 36", SSTV_F_R36, 240, 360, 88.0 },
    { 12, "Robot 72", SSTV_F_R72, 240, 720, 138.0 },
};

static const struct pmode *pm(int vis)
{
    for (unsigned i = 0; i < sizeof paper / sizeof paper[0]; i++)
        if (paper[i].vis == vis)
            return &paper[i];
    return 0;
}

/* one colour's scan of Scottie: @c 0 R, 1 G, 2 B */
static void rgb_scan(struct enc *e, int y, int h, int c, double ms)
{
    for (int x = 0; x < W; x++) {
        double p[3];

        pixel(x, y, h, p);
        tone(e, hz(p[c]), ms / W);
    }
}

/* the starting sync; then each line: separator, green, separator, blue,
 * sync, porch, red */
static void send_scottie(struct enc *e, const struct pmode *m)
{
    header(e, m->vis);
    tone(e, 1200, 9.0);
    for (int y = 0; y < m->lines; y++) {
        tone(e, 1500, 1.5);
        rgb_scan(e, y, m->lines, 1, m->scan_ms);
        tone(e, 1500, 1.5);
        rgb_scan(e, y, m->lines, 2, m->scan_ms);
        tone(e, 1200, 9.0);
        tone(e, 1500, 1.5);
        rgb_scan(e, y, m->lines, 0, m->scan_ms);
    }
}

/* a Y, R-Y or B-Y scan (@c 0, 1, 2) of line @y; the colour differences
 * the mean of lines @y and @y2 (@y2 = @y: that line's own) */
static void yc_scan(struct enc *e, int y, int y2, int h, int c, double ms)
{
    for (int x = 0; x < W; x++) {
        double a[3], b[3], v[2][3];

        pixel(x, y, h, a);
        pixel(x, y2, h, b);
        to_yc(a, &v[0][0], &v[0][1], &v[0][2]);
        to_yc(b, &v[1][0], &v[1][1], &v[1][2]);
        tone(e, hz(c ? (v[0][c] + v[1][c]) / 2 : v[0][0]), ms / W);
    }
}

/* each line: sync, porch, Y, separator (even 1500, odd 2300 Hz), porch,
 * R-Y (even) or B-Y (odd) of the pair */
static void send_r36(struct enc *e, const struct pmode *m)
{
    header(e, m->vis);
    for (int y = 0; y < m->lines; y++) {
        int odd = y & 1;

        tone(e, 1200, 9.0);
        tone(e, 1500, 3.0);
        yc_scan(e, y, y, m->lines, 0, 88.0);
        tone(e, odd ? 2300 : 1500, 4.5);
        tone(e, 1900, 1.5);
        yc_scan(e, y, odd ? y - 1 : y + 1, m->lines, odd ? 2 : 1, 44.0);
    }
}

/* each line: sync, porch, Y, separator, porch, R-Y, separator, porch, B-Y */
static void send_r72(struct enc *e, const struct pmode *m)
{
    header(e, m->vis);
    for (int y = 0; y < m->lines; y++) {
        tone(e, 1200, 9.0);
        tone(e, 1500, 3.0);
        yc_scan(e, y, y, m->lines, 0, 138.0);
        tone(e, 1500, 4.5);
        tone(e, 1900, 1.5);
        yc_scan(e, y, y, m->lines, 1, 69.0);
        tone(e, 2300, 4.5);
        tone(e, 1500, 1.5);
        yc_scan(e, y, y, m->lines, 2, 69.0);
    }
}

static void send(struct enc *e, const struct pmode *m)
{
    if (m->family == SSTV_F_SCOTTIE)
        send_scottie(e, m);
    else if (m->family == SSTV_F_R36)
        send_r36(e, m);
    else
        send_r72(e, m);
}

static void enc_init(struct enc *e, int16_t *buf, long max, double rate)
{
    memset(e, 0, sizeof *e);
    e->rate = rate;
    e->clock = 1;
    e->amp = 8000;
    e->rng = 12345;
    e->out = buf;
    e->max = max;
}

/* SNR in 3 kHz: the tone's power over the noise's in 3 kHz (of rate / 2) */
static void enc_snr(struct enc *e, double db)
{
    e->sigma = e->amp / sqrt(2) / pow(10, db / 20) * sqrt(e->rate / 2 / 3000);
}

/* ------------------------------------------------------------ the receiver's side */

#define ROWS 256
static struct {
    int starts, ends, lost, vis, lines, last_y, in_order;
    uint8_t pic[ROWS][SSTV_PD_W * 3];
} rx;

static void on_start(int vis)
{
    rx.starts++;
    rx.vis = vis;
    rx.last_y = -1;
    rx.in_order = 1;
}

static void on_line(int y, const uint8_t *rgb)
{
    if (y < 0 || y >= ROWS)
        return;
    memcpy(rx.pic[y], rgb, SSTV_PD_W * 3);
    rx.lines++;
    if (y != rx.last_y + 1)
        rx.in_order = 0;
    rx.last_y = y;
}

static void on_end(int lost)
{
    rx.ends++;
    rx.lost += lost;
}

static struct sstv_pd dec;
static const struct sstv_pd_cb cbs = { on_start, on_line, on_end };

static void rx_clear(void)
{
    memset(&rx, 0, sizeof rx);
    sstv_pd_init(&dec, &cbs);
}

static void feed(const int16_t *x, long n)
{
    for (long i = 0; i < n; i += 240)
        sstv_pd_push(&dec, x + i, (uint32_t)(n - i < 240 ? n - i : 240));
}

/* the mean |error| a channel over the picture, against what was sent (the
 * same 320 x lines: no scaling in these modes) */
static double picture_error(const struct pmode *m)
{
    double sum = 0, c[3];
    long n = 0;

    for (int y = 0; y < m->lines; y++)
        for (int x = 0; x < W; x++) {
            pixel(x, y, m->lines, c);
            for (int i = 0; i < 3; i++, n++)
                sum += fabs(c[i] - rx.pic[y][x * 3 + i]);
        }
    return sum / n;
}

static int16_t buf[300 * 16000 + 16000];
#define BUF_N ((long)(sizeof buf / sizeof buf[0]))

/* a picture of @vis sent and decoded: its mean error a channel (0..255),
 * or 999 if it did not come out whole */
static double round_trip(int vis, double snr, double off, double clock, int via16k)
{
    const struct pmode *m = pm(vis);
    struct enc e;
    double err;

    enc_init(&e, buf, BUF_N, via16k ? 16000 : 12000);
    e.off = off;
    e.clock = clock;
    if (snr < 99)
        enc_snr(&e, snr);
    quiet(&e, 700);
    send(&e, m);
    quiet(&e, 300);
    rx_clear();
    if (via16k) {
        static int16_t b12[BUF_N];
        struct sstv_rs r;
        long k = 0;
        int16_t y;

        sstv_rs_reset(&r);
        for (long i = 0; i < e.n; i++)
            if (sstv_rs_put(&r, buf[i], &y))
                b12[k++] = y;
        feed(b12, k);
    } else {
        feed(buf, e.n);
    }
    if (rx.starts != 1 || rx.ends != 1 || rx.lost || rx.vis != vis || !rx.in_order || rx.lines != m->lines) {
        printf("  %s snr %.0f off %.0f clock %.4f: starts %d ends %d lost %d vis %d lines %d of %d order %d\n",
               m->name, snr, off, clock, rx.starts, rx.ends, rx.lost, rx.vis, rx.lines, m->lines, rx.in_order);
        return 999;
    }
    err = picture_error(m);
    printf("  %s%s snr %s%.0f dB, %+.0f Hz, clock %+.2f %%%s: mean error %.1f of 255\n", m->name,
           pattern ? " (rows test)" : "", snr < 99 ? "" : ">", snr < 99 ? snr : 99.0, off, (clock - 1) * 100,
           via16k ? ", 16 kHz feed" : "", err);
    return err;
}

/* ------------------------------------------------------------ the tests */

/* the table against the paper: codes, names, lines, scan times, and the
 * transmission times it gives apart from them */
static void test_table(void)
{
    for (unsigned i = 0; i < sizeof paper / sizeof paper[0]; i++) {
        const struct pmode *p = &paper[i];
        const struct sstv_pd_mode *m = sstv_pd_mode(p->vis);

        CHECK(m != 0);
        if (!m)
            continue;
        CHECK_STR(m->name, p->name);
        CHECK_EQ(m->family, p->family);
        CHECK_EQ(m->lines, p->lines);
        CHECK_EQ(m->w, 320);
        CHECK_EQ((int)m->scan_us, (int)lround(p->scan_ms * 1000));
        CHECK_EQ(sstv_pd_tenths(p->vis), p->tenths);
        CHECK_EQ(sstv_pd_rows(p->vis), p->lines);
    }
    CHECK(!sstv_pd_mode(44));           /* Martin's: not ours */
    CHECK(!sstv_pd_mode(40));
    CHECK(!sstv_pd_mode(55));           /* Wrasse SC2-180: not done */
    CHECK(sizeof(struct sstv_pd) < 16 * 1024);
}

static void test_clean(void)
{
    for (unsigned i = 0; i < sizeof paper / sizeof paper[0]; i++)
        CHECK(round_trip(paper[i].vis, 100, 0, 1, 0) < 8);
}

/* the mean |error| a channel of row @y alone */
static double row_error(const struct pmode *m, int y)
{
    double sum = 0, c[3];

    for (int x = 0; x < W; x++) {
        pixel(x, y, m->lines, c);
        for (int i = 0; i < 3; i++)
            sum += fabs(c[i] - rx.pic[y][x * 3 + i]);
    }
    return sum / (3 * W);
}

/* Scottie's first line: its green and blue come before its sync, after the
 * 9 ms starting sync that only this line has; placed without it they would
 * be 9 ms (20 pixels of S1) off, in this line only */
static void test_first_line(void)
{
    static const int codes[] = { 60, 56, 76 };

    for (int i = 0; i < 3; i++) {
        round_trip(codes[i], 100, 0, 1, 0);
        CHECK(row_error(pm(codes[i]), 0) < 4);
        CHECK(row_error(pm(codes[i]), 1) < 4);
    }
}

/* noise, tuning and a sender's clock off: the picture still there */
static void test_hard(void)
{
    double clean = round_trip(60, 100, 0, 1, 0);

    CHECK(round_trip(60, 20, 0, 1, 0) < 14);
    CHECK(round_trip(60, 100, 80, 1, 0) < 9);
    CHECK(round_trip(60, 100, -120, 1, 0) < 9);
    CHECK(round_trip(60, 100, 0, 1.003, 0) < 5);
    CHECK(round_trip(60, 100, 0, 0.997, 0) < 5);
    CHECK(round_trip(60, 15, 50, 1.002, 0) < 25);
    CHECK(round_trip(56, 15, -50, 0.998, 0) < 25);
    CHECK(round_trip(76, 15, 30, 1.001, 0) < 25);
    CHECK(round_trip(8, 20, 0, 1, 0) < 22);    /* Robot 36's pixels are short: more noise in each */
    CHECK(round_trip(8, 100, 80, 1, 0) < 10);
    CHECK(round_trip(8, 100, -120, 1, 0) < 10);
    CHECK(round_trip(8, 100, 0, 1.003, 0) < 8);
    CHECK(round_trip(8, 100, 0, 0.997, 0) < 8);
    CHECK(round_trip(8, 15, 50, 1.002, 0) < 36);
    CHECK(round_trip(12, 15, -50, 0.998, 0) < 32);
    /* noise makes it worse, not better: the error measure means something */
    CHECK(round_trip(60, 12, 0, 1, 0) > clean);
}

/* as on the radio: the 16 kHz feed through sstv_pic.c's resampler */
static void test_feed(void)
{
    CHECK(round_trip(60, 100, 0, 1, 1) < 8);
    CHECK(round_trip(60, 18, -60, 1.002, 1) < 18);
    CHECK(round_trip(8, 100, 0, 1, 1) < 10);
    CHECK(round_trip(8, 18, -60, 1.002, 1) < 26);
}

/* Scottie's sync is mid-line: red follows it, green and blue come before.
 * Rows red and green two at a time: red read from the wrong line (the next
 * or the one before) would make every other row yellow or black. Robot
 * 36's R-Y (even line) and B-Y (odd) belong to the same pair: paired the
 * wrong way (odd with the next even) the red and blue pairs would mix. */
static void test_lines(void)
{
    int bad;

    pattern = 1;
    CHECK(round_trip(60, 100, 0, 1, 0) < 10);
    bad = 0;
    for (int y = 0; y < 256; y++) {
        const uint8_t *p = &rx.pic[y][160 * 3];
        int red = y % 4 < 2;

        bad += red ? !(p[0] > 200 && p[1] < 50) : !(p[0] < 50 && p[1] > 200);
    }
    CHECK_EQ(bad, 0);

    pattern = 2;
    CHECK(round_trip(8, 100, 0, 1, 0) < 16);
    bad = 0;
    for (int y = 0; y < 240; y++) {
        const uint8_t *p = &rx.pic[y][160 * 3];
        int red = !(y / 2 % 2);

        bad += red ? !(p[0] > 180 && p[2] < 70) : !(p[2] > 180 && p[0] < 70);
    }
    CHECK_EQ(bad, 0);
    pattern = 0;
}

/* the slant measured on Scottie S1: the diagonal band's left edge where it
 * was sent (within 2 pixels), the sender's clock 0.4 % either way */
static int band_x(int y)
{
    for (int x = W / 2 + 4; x < W; x++) {
        const uint8_t *p = &rx.pic[y][x * 3];

        if (p[0] < 70 && p[1] < 70 && p[2] < 70)
            return x;
    }
    return -1;
}

static void test_slant(void)
{
    for (int i = 0; i < 2; i++) {
        double clock = i ? 1.004 : 0.996;

        round_trip(60, 100, 0, clock, 0);
        for (int y = 140; y < 256; y += 50) {
            int want = y * W / 256, got = band_x(y);

            CHECK(got >= want - 2 && got <= want + 2);
            if (got < want - 2 || got > want + 2)
                printf("  slant %+.1f %%: row %d band at %d, want %d\n", (clock - 1) * 100, y, got, want);
        }
    }
}

/* every code of ours picks its mode (the header 100 Hz high), PD's too;
 * Martin's and Wrasse's start nothing */
static void test_vis(void)
{
    static const int ours[] = { 60, 56, 76, 8, 12, 93, 94, 95, 96, 97, 98, 99 };
    static const int not_ours[] = { 44, 40, 55, 113 };
    struct enc e;

    for (unsigned i = 0; i < sizeof ours / sizeof ours[0]; i++) {
        enc_init(&e, buf, BUF_N, 12000);
        e.off = 100;
        quiet(&e, 500);
        header(&e, ours[i]);
        tone(&e, 1500, 1000);           /* under 8 of Robot 36's lines: not lost yet */
        rx_clear();
        feed(buf, e.n);
        CHECK_EQ(rx.starts, 1);
        CHECK_EQ(rx.vis, ours[i]);
        CHECK(sstv_pd_busy(&dec));
    }
    for (unsigned i = 0; i < sizeof not_ours / sizeof not_ours[0]; i++) {
        enc_init(&e, buf, BUF_N, 12000);
        quiet(&e, 500);
        header(&e, not_ours[i]);
        tone(&e, 1500, 3000);
        rx_clear();
        feed(buf, e.n);
        CHECK_EQ(rx.starts, 0);
    }
}

/* a header and then nothing: started, then lost, and looking again */
static void test_lost(void)
{
    static const int codes[] = { 60, 8 };
    struct enc e;

    for (int i = 0; i < 2; i++) {
        enc_init(&e, buf, BUF_N, 12000);
        enc_snr(&e, 20);
        quiet(&e, 500);
        header(&e, codes[i]);
        quiet(&e, 8000);
        rx_clear();
        feed(buf, e.n);
        CHECK_EQ(rx.starts, 1);
        CHECK_EQ(rx.ends, 1);
        CHECK_EQ(rx.lost, 1);
        CHECK(!sstv_pd_busy(&dec));
        CHECK(rx.lines < 20);
    }
}

/* Robot 36 then Scottie S1: both, whole */
static void test_two(void)
{
    struct enc e;

    enc_init(&e, buf, BUF_N, 12000);
    enc_snr(&e, 25);
    quiet(&e, 500);
    send(&e, pm(8));
    quiet(&e, 1000);
    send(&e, pm(60));
    quiet(&e, 300);
    rx_clear();
    feed(buf, e.n);
    CHECK_EQ(rx.starts, 2);
    CHECK_EQ(rx.ends, 2);
    CHECK_EQ(rx.lost, 0);
    CHECK_EQ(rx.vis, 60);
    CHECK_EQ(rx.lines, 240 + 256);
    CHECK(picture_error(pm(60)) < 12);
}

int main(void)
{
    test_table();
    test_clean();
    test_first_line();
    test_hard();
    test_feed();
    test_lines();
    test_slant();
    test_vis();
    test_lost();
    test_two();
    return check_done("sstv_modes");
}
