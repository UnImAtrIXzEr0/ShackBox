/* SSTV PD modes, receive: see sstv_pd.h (the format and its source) */
#include <string.h>
#include "sstv_pd.h"

/* Barber's PD table (sstv_pd.h): VIS code, size, scan time */
static const struct sstv_pd_mode modes[] = {
    { 93, "PD50", 320, 256, 91520 },
    { 99, "PD90", 320, 256, 170240 },
    { 95, "PD120", 640, 496, 121600 },
    { 98, "PD160", 512, 400, 195584 },
    { 96, "PD180", 640, 496, 183040 },
    { 97, "PD240", 640, 496, 244480 },
    { 94, "PD290", 800, 616, 228800 },
};

#define SYNC_US   20000                 /* the paper's sync, 1200 Hz */
#define PORCH_US  2080                  /* ... and porch, 1500 Hz */
#define RATE      12000
#define Q16_US(us) ((int64_t)(us) * (RATE << 4) * 4096 / 1000000)    /* microseconds to samples << 16 */
#define SYNC_N    (SYNC_US * RATE / 1000000)                          /* 240 samples */

/* frequencies in quarter Hz */
#define F4(hz)    ((hz) * 4)
#define BLACK4    F4(1500)
#define SPAN4     F4(800)               /* 1500..2300 Hz: 0..255 */

#define BLK_N     12                    /* samples a block: 1 ms */
#define BIT_B     30                    /* a VIS bit, blocks */
#define VIS_TOL4  F4(60)                /* a bit within this of its tone */
#define LEAD_TOL4 F4(25)                /* the leader's two halves agree */
#define TUNE4     F4(250)               /* tuned this far off at most */
#define CAND_B    8                     /* the best place of a header seen, over this many ms */
#define W_FIRST   180                   /* the first sync looked for this far (samples) each side, */
#define W_NEXT    60                    /* ... the others */
#define MISS_MAX  8                     /* syncs missed in a row: lost */

/* the mixer: 32767 cos(2 pi 1700 n / 12000), n 0..119 (17 turns in 120
 * samples); sin at n is cos at n + 90. Made by a script:
 * round(32767 * cos(2 * pi * 17 * n / 120)) */
static const int16_t mix_cos[120] = {
    32767, 20621, -6813, -29196, -29934, -8481, 19260, 32722, 21925, -5126, -28377, -30591,
    -10126, 17846, 32587, 23170, -3425, -27481, -31163, -11743, 16384, 32364, 24351, -1715,
    -26509, -31650, -13328, 14876, 32051, 25465, 0, -25465, -32051, -14876, 13328, 31650,
    26509, 1715, -24351, -32364, -16383, 11743, 31163, 27481, 3425, -23170, -32587, -17846,
    10126, 30591, 28377, 5126, -21925, -32722, -19260, 8481, 29934, 29196, 6813, -20621,
    -32767, -20621, 6813, 29196, 29934, 8481, -19260, -32722, -21925, 5126, 28377, 30591,
    10126, -17846, -32587, -23170, 3425, 27481, 31163, 11743, -16384, -32364, -24351, 1715,
    26509, 31650, 13328, -14876, -32051, -25465, 0, 25465, 32051, 14876, -13328, -31650,
    -26509, -1715, 24351, 32364, 16383, -11743, -31163, -27481, -3425, 23170, 32587, 17846,
    -10126, -30591, -28377, -5126, 21925, 32722, 19260, -8481, -29934, -29196, -6813, 20621,
};
#define MIX_HZ 1700

/* the low-pass after the mixer: 31 taps, a Hamming-windowed sinc cut at
 * 1300 Hz, Q15 summing to 32768 (0 dB to 600 Hz, -4 at 1200, under -55 dB
 * from 2000 Hz: the mixer's image at -2800..-4000 Hz is gone) */
static const int16_t lpf[SSTV_PD_TAPS] = {
    -39, -7, 52, 139, 206, 162, -72, -477, -875, -959, -416, 899, 2826, 4898, 6498, 7098,
    6498, 4898, 2826, 899, -416, -959, -875, -477, -72, 162, 206, 139, 52, -7, -39,
};

/* 65536 / (2 pi) atan(i / 256), i 0..256: an eighth of a turn in 1/65536 turns */
static const int16_t atan_t[257] = {
    0, 41, 81, 122, 163, 204, 244, 285, 326, 367, 407, 448, 489, 529, 570, 610, 651, 692, 732,
    773, 813, 854, 894, 935, 975, 1015, 1056, 1096, 1136, 1177, 1217, 1257, 1297, 1337, 1377,
    1417, 1457, 1497, 1537, 1577, 1617, 1656, 1696, 1736, 1775, 1815, 1854, 1894, 1933, 1973,
    2012, 2051, 2090, 2129, 2168, 2207, 2246, 2285, 2324, 2363, 2401, 2440, 2478, 2517, 2555,
    2594, 2632, 2670, 2708, 2746, 2784, 2822, 2860, 2897, 2935, 2973, 3010, 3047, 3085, 3122,
    3159, 3196, 3233, 3270, 3307, 3344, 3380, 3417, 3453, 3490, 3526, 3562, 3599, 3635, 3670,
    3706, 3742, 3778, 3813, 3849, 3884, 3920, 3955, 3990, 4025, 4060, 4095, 4129, 4164, 4199,
    4233, 4267, 4302, 4336, 4370, 4404, 4438, 4471, 4505, 4539, 4572, 4605, 4639, 4672, 4705,
    4738, 4771, 4803, 4836, 4869, 4901, 4933, 4966, 4998, 5030, 5062, 5094, 5125, 5157, 5188,
    5220, 5251, 5282, 5313, 5344, 5375, 5406, 5437, 5467, 5498, 5528, 5559, 5589, 5619, 5649,
    5679, 5708, 5738, 5768, 5797, 5826, 5856, 5885, 5914, 5943, 5972, 6000, 6029, 6058, 6086,
    6114, 6142, 6171, 6199, 6227, 6254, 6282, 6310, 6337, 6365, 6392, 6419, 6446, 6473, 6500,
    6527, 6554, 6580, 6607, 6633, 6660, 6686, 6712, 6738, 6764, 6790, 6815, 6841, 6867, 6892,
    6917, 6943, 6968, 6993, 7018, 7043, 7068, 7092, 7117, 7141, 7166, 7190, 7214, 7238, 7262,
    7286, 7310, 7334, 7358, 7381, 7405, 7428, 7451, 7475, 7498, 7521, 7544, 7566, 7589, 7612,
    7635, 7657, 7679, 7702, 7724, 7746, 7768, 7790, 7812, 7834, 7856, 7877, 7899, 7920, 7942,
    7963, 7984, 8005, 8026, 8047, 8068, 8089, 8110, 8131, 8151, 8172, 8192,
};

const struct sstv_pd_mode *sstv_pd_mode(int vis)
{
    for (unsigned i = 0; i < sizeof modes / sizeof modes[0]; i++)
        if (modes[i].vis == vis)
            return &modes[i];
    return 0;
}

int sstv_pd_rows(int vis)
{
    const struct sstv_pd_mode *m = sstv_pd_mode(vis);

    return m ? m->lines * SSTV_PD_W / m->w : 0;
}

static uint32_t pair_us(const struct sstv_pd_mode *m)
{
    return SYNC_US + PORCH_US + 4 * m->scan_us;
}

int sstv_pd_tenths(int vis)
{
    const struct sstv_pd_mode *m = sstv_pd_mode(vis);

    return m ? (int)(((uint64_t)(m->lines / 2) * pair_us(m) + 50000) / 100000) : 0;
}

void sstv_pd_reset(struct sstv_pd *d)
{
    struct sstv_pd_cb cb = d->cb;

    memset(d, 0, sizeof *d);
    d->cb = cb;
}

void sstv_pd_init(struct sstv_pd *d, const struct sstv_pd_cb *cb)
{
    d->cb = *cb;
    sstv_pd_reset(d);
}

int sstv_pd_busy(const struct sstv_pd *d)
{
    return d->m != 0;
}

/* ------------------------------------------------------------ the frequency */

/* atan2(@y, @x) in 1/65536 turns, -32768..32768 */
static int32_t angle(int64_t y, int64_t x)
{
    uint64_t ax = x < 0 ? (uint64_t)-x : (uint64_t)x, ay = y < 0 ? (uint64_t)-y : (uint64_t)y;
    uint32_t lo, hi, r;
    int32_t a;

    while ((ax | ay) >> 15) {
        ax >>= 1;
        ay >>= 1;
    }
    if (!ax && !ay)
        return 0;
    lo = (uint32_t)(ax < ay ? ax : ay);
    hi = (uint32_t)(ax < ay ? ay : ax);
    r = (lo << 16) / hi;                /* 0..65536 */
    a = atan_t[r >> 8];
    if (r < 65536)
        a += (int32_t)(atan_t[(r >> 8) + 1] - atan_t[r >> 8]) * (int32_t)(r & 255) >> 8;
    if (ay > ax)
        a = 16384 - a;
    if (x < 0)
        a = 32768 - a;
    return y < 0 ? -a : a;
}

/* one sample in: its frequency (quarter Hz) out. Mixed down by 1700 Hz,
 * low-passed, and the phase step from the sample before. */
static int32_t freq4(struct sstv_pd *d, int16_t x)
{
    int32_t c = mix_cos[d->ph], s = mix_cos[d->ph < 30 ? d->ph + 90 : d->ph - 30];
    int32_t ai = 0, aq = 0, a;
    const int16_t *pi, *pq;

    d->ph = d->ph == 119 ? 0 : d->ph + 1;
    d->xn = d->xn ? d->xn - 1 : SSTV_PD_TAPS - 1;
    d->xi[d->xn] = d->xi[d->xn + SSTV_PD_TAPS] = (int16_t)(x * c >> 15);
    d->xq[d->xn] = d->xq[d->xn + SSTV_PD_TAPS] = (int16_t)(-(x * s) >> 15);
    pi = &d->xi[d->xn];
    pq = &d->xq[d->xn];
    for (int k = 0; k < SSTV_PD_TAPS; k++) {
        ai += lpf[k] * pi[k];
        aq += lpf[k] * pq[k];
    }
    ai >>= 8;                           /* 23 bits */
    aq >>= 8;
    a = angle((int64_t)d->li * aq - (int64_t)d->lq * ai, (int64_t)d->li * ai + (int64_t)d->lq * aq);
    d->li = ai;
    d->lq = aq;
    /* a turn a sample is 12000 Hz: 48000 quarter Hz per 65536 */
    return F4(MIX_HZ) + a * 375 / 512;
}

static int32_t ring(const struct sstv_pd *d, int64_t i)
{
    return d->f[(uint32_t)i & (SSTV_PD_RING - 1)];
}

/* ------------------------------------------------------------ the VIS */

/* the mean of blocks [@a, @b), quarter Hz */
static int32_t blk_mean(const struct sstv_pd *d, uint32_t a, uint32_t b)
{
    int32_t s = 0;

    for (uint32_t k = a; k < b; k++)
        s += d->blk[k & (SSTV_PD_BLKS - 1)];
    return s / (int32_t)(BLK_N * (b - a));
}

static int32_t absl(int32_t v)
{
    return v < 0 ? -v : v;
}

/* a picture begins at the header's best place */
static void begin(struct sstv_pd *d)
{
    d->m = sstv_pd_mode(d->cand_vis);
    d->cand = 0;
    if (!d->m)
        return;
    d->nominal = d->period = Q16_US(pair_us(d->m));
    d->pred = (int64_t)d->cand_at * BLK_N << 16;
    d->off4 = d->cand_off4;
    d->frame = d->miss = d->acc_n = d->stage = 0;
    d->frames = d->m->lines / 2;
    d->rows = d->m->lines * SSTV_PD_W / d->m->w;
    if (d->cb.start)
        d->cb.start(d->m->vis);
}

/* A header whose stop bit ended at the block boundary just reached? The
 * leader's last 90 ms (their mean is 1900 Hz: the tuning), then the start
 * bit, eight bits and the stop bit, each its middle 20 ms of 30. A PD
 * code with even parity: the place with the least error over CAND_B ms. */
static void vis(struct sstv_pd *d)
{
    uint32_t b = d->nb;
    int32_t l1, l2, off4, score = 0;
    int ones = 0, code = 0, ok = 1;

    if (b >= 400) {
        l1 = blk_mean(d, b - 395, b - 350);
        l2 = blk_mean(d, b - 350, b - 305);
        off4 = (l1 + l2) / 2 - F4(1900);
        ok = absl(l1 - l2) <= LEAD_TOL4 && absl(off4) <= TUNE4;
        for (int j = 0; j < 10 && ok; j++) {
            uint32_t a = b - 10 * BIT_B + (uint32_t)j * BIT_B + 5;
            int32_t m = blk_mean(d, a, a + 20) - off4;

            if (j == 0 || j == 9) {
                ok = absl(m - F4(1200)) <= VIS_TOL4;
                score += absl(m - F4(1200));
            } else if (absl(m - F4(1100)) <= VIS_TOL4) {
                ones++;
                if (j < 8)
                    code |= 1 << (j - 1);
                score += absl(m - F4(1100));
            } else if (absl(m - F4(1300)) <= VIS_TOL4) {
                score += absl(m - F4(1300));
            } else {
                ok = 0;
            }
        }
        if (ok && !(ones & 1) && sstv_pd_mode(code)) {
            if (!d->cand) {
                d->cand = 1;
                d->cand_first = b;
                d->cand_score = 0x7FFFFFFF;
            }
            if (score < d->cand_score) {
                d->cand_score = score;
                d->cand_at = b;
                d->cand_vis = code;
                d->cand_off4 = off4;
            }
        }
    }
    if (d->cand && b >= d->cand_first + CAND_B)
        begin(d);
}

/* ------------------------------------------------------------ the picture */

static uint8_t clamp8(int32_t v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255  ? 255 : v);
}

/* the paper's Appendix B, Y, R-Y, B-Y (0..255) to R, G, B: its factors
 * times 1000, over 256000, rounded */
static uint8_t yc(int32_t v)
{
    return clamp8((v + (v < 0 ? -128000 : 128000)) / 256000);
}

static void to_rgb(int y, int ry, int by, uint8_t *out)
{
    int32_t l = 298082 * (y - 16);

    out[0] = yc(l + 408583 * (ry - 128));
    out[1] = yc(l - 100291 * (by - 128) - 208120 * (ry - 128));
    out[2] = yc(l + 516411 * (by - 128));
}

static void finish(struct sstv_pd *d, int lost)
{
    d->m = 0;
    d->cand = 0;
    if (d->cb.end)
        d->cb.end(lost);
}

/* the source rows gathered into acc[] out as their row of the picture */
static void flush(struct sstv_pd *d)
{
    int n = d->acc_n;

    if (!n)
        return;
    for (int i = 0; i < SSTV_PD_W * 3; i++)
        d->rgb[i] = (uint8_t)((d->acc[i] + n / 2) / n);
    d->acc_n = 0;
    if (d->cb.line)
        d->cb.line(d->acc_row, d->rgb);
}

/* source row @sy, its Y in @y, into the picture's rows */
static void row(struct sstv_pd *d, int sy, const uint8_t *y)
{
    int dy = sy * d->rows / d->m->lines;
    uint8_t px[3];

    if (d->acc_n && dy != d->acc_row)
        flush(d);
    if (!d->acc_n)
        memset(d->acc, 0, sizeof d->acc);
    d->acc_row = dy;
    for (int x = 0; x < SSTV_PD_W; x++) {
        to_rgb(y[x], d->comp[1][x], d->comp[2][x], px);
        d->acc[x * 3] += px[0];
        d->acc[x * 3 + 1] += px[1];
        d->acc[x * 3 + 2] += px[2];
    }
    d->acc_n++;
    if (sy == d->m->lines - 1)
        flush(d);
}

/* +1 a sample under the sync's threshold, else -1 */
static int low(const struct sstv_pd *d, int64_t i, int32_t thr)
{
    return ring(d, i) < thr ? 1 : -1;
}

/* A pair of lines, a step at a time as its samples come (so that only a
 * scan's worth is kept): first the sync, looked for about where it should
 * be; then each of the four scans read from it, each picture pixel the
 * mean frequency over its part of the scan. The sync's place: the most
 * samples under 1350 Hz in its 20 ms, and over it in the porch's 2 ms
 * after, those counted PORCH_K times (the first sync follows the VIS's
 * 1200 Hz stop bit: only its end, the porch, tells where it is); the
 * middle of a tie. */
#define PORCH_N   24                    /* the porch's 2.08 ms, whole samples */
#define PORCH_K   4
#define SYNC_MAX  (SYNC_N + PORCH_K * PORCH_N)

static int search_w(const struct sstv_pd *d)
{
    return d->frame ? W_NEXT : W_FIRST;
}

static void sync_step(struct sstv_pd *d)
{
    int w = search_w(d);
    int64_t p0 = (d->pred + 32768) >> 16, s, best_s, t;
    int32_t thr = F4(1350) + d->off4;
    int sc = 0, po = 0, best, run_end;

    s = p0 - w;
    for (int i = 0; i < SYNC_N; i++)
        sc += low(d, s + i, thr);
    for (int i = 0; i < PORCH_N; i++)
        po -= low(d, s + SYNC_N + i, thr);
    best = sc + PORCH_K * po;
    best_s = s;
    run_end = 0;
    for (s = p0 - w + 1; s <= p0 + w; s++) {
        int edge = low(d, s + SYNC_N - 1, thr);

        sc += edge - low(d, s - 1, thr);
        po += edge - low(d, s + SYNC_N + PORCH_N - 1, thr);
        if (sc + PORCH_K * po > best) {
            best = sc + PORCH_K * po;
            best_s = s;
            run_end = 0;
        } else if (sc + PORCH_K * po == best && s == best_s + run_end + 1) {
            run_end++;
        }
    }
    best_s += run_end / 2;
    if (best >= SYNC_MAX / 2) {
        int32_t sum = 0;

        t = best_s << 16;
        if (d->frame) {
            int64_t lim = d->nominal / 50;

            d->period += (t - d->pred) / 8;
            if (d->period > d->nominal + lim)
                d->period = d->nominal + lim;
            if (d->period < d->nominal - lim)
                d->period = d->nominal - lim;
        }
        for (int i = 24; i < SYNC_N - 24; i++)
            sum += ring(d, best_s + i);
        sum /= SYNC_N - 48;
        if (absl(sum - F4(1200) - d->off4) < F4(100))
            d->off4 += (sum - F4(1200) - d->off4) / 8;
        d->miss = 0;
    } else {
        t = d->pred;
        d->miss++;
    }
    /* the sender's clock as the syncs have measured it: the scans as much
     * longer or shorter as the pair (the slant within a line) */
    d->t = t;
    d->scan = Q16_US(d->m->scan_us) * d->period / d->nominal;
    d->base = t + Q16_US(SYNC_US + PORCH_US) * d->period / d->nominal;
    d->stage = 1;
}

/* scan @c (0 Y, 1 R-Y, 2 B-Y, 3 Y), its samples all in */
static void scan_step(struct sstv_pd *d, int c)
{
    int64_t at = d->base + c * d->scan;
    int32_t lo = BLACK4 - F4(100) + d->off4, hi = BLACK4 + SPAN4 + F4(100) + d->off4;

    for (int x = 0; x < SSTV_PD_W; x++) {
        int64_t a = (at + x * d->scan / SSTV_PD_W + 32768) >> 16;
        int64_t b = (at + (x + 1) * d->scan / SSTV_PD_W + 32768) >> 16;
        int32_t sum = 0, v;

        if (b <= a)
            b = a + 1;
        for (int64_t i = a; i < b; i++) {
            int32_t f = ring(d, i);     /* a click (noise) counts no more than the band's edge */

            sum += f < lo ? lo : f > hi ? hi : f;
        }
        v = sum / (int32_t)(b - a) - BLACK4 - d->off4;
        d->comp[c][x] = v <= 0 ? 0 : clamp8((v * 255 + SPAN4 / 2) / SPAN4);
    }
    d->stage = c + 2;
}

/* the pair done: its two rows out, the next pair's sync looked for */
static void pair_done(struct sstv_pd *d)
{
    row(d, 2 * d->frame, d->comp[0]);
    row(d, 2 * d->frame + 1, d->comp[3]);
    d->frame++;
    d->pred = d->t + d->period;
    d->stage = 0;
    if (d->frame >= d->frames) {
        finish(d, 0);
    } else if (d->miss >= MISS_MAX) {
        flush(d);
        finish(d, 1);
    }
}

/* the next step's samples all in: the sync's latest place and its porch,
 * or the scan's end */
static int step_ready(const struct sstv_pd *d)
{
    if (!d->stage)
        return d->n > ((d->pred + 32768) >> 16) + search_w(d) + SYNC_N + PORCH_N;
    return d->n > ((d->base + (d->stage) * d->scan + 32768) >> 16);
}

void sstv_pd_push(struct sstv_pd *d, const int16_t *x, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        int32_t f = freq4(d, x[i]);

        d->f[(uint32_t)d->n & (SSTV_PD_RING - 1)] = (int16_t)(f < -32768 ? -32768 : f > 32767 ? 32767 : f);
        d->n++;
        d->blk_sum += f;
        if (d->n % BLK_N == 0) {
            d->blk[d->nb & (SSTV_PD_BLKS - 1)] = d->blk_sum;
            d->blk_sum = 0;
            d->nb++;
            if (!d->m)
                vis(d);
        }
        while (d->m && step_ready(d)) {
            if (!d->stage)
                sync_step(d);
            else if (d->stage <= 4)
                scan_step(d, d->stage - 1);
            if (d->stage == 5)
                pair_done(d);
        }
    }
}
