/* dtmf_det.c: synthetic DTMF at 8 kHz (sines from our own series, no
 * libm): every digit, the tone and gap times, levels, twist, mistuning,
 * noise, and voice-like sounds that must not be taken for digits */
#include <stdio.h>
#include "host.h"
#include "../app/dtmf_det.c"

#define RATE  8000
#define MAXN  (RATE * 12)

static const int rows[4] = { 697, 770, 852, 941 };
static const int cols[4] = { 1209, 1336, 1477, 1633 };
static const char keymap[] = "123A456B789C*0#D";

static int16_t buf[MAXN];
static double acc[MAXN];
static int len;

static const double PI = 3.14159265358979323846;

static double my_sin(double x)          /* to 1e-12 near 0 after reduction */
{
    double t, s, x2;

    while (x > PI)
        x -= 2 * PI;
    while (x < -PI)
        x += 2 * PI;
    x2 = x * x;
    t = x;
    s = x;
    for (int k = 1; k < 20; k++) {
        t *= -x2 / ((2 * k) * (2 * k + 1));
        s += t;
    }
    return s;
}

static double my_pow10(double db20)    /* 10^(db/20) */
{
    double r = 1, f = 1.12201845430196343559;  /* 10^(1/20) */
    int n = (int)(db20 < 0 ? -db20 : db20);

    for (int i = 0; i < n; i++)
        r *= f;
    return db20 < 0 ? 1 / r : r;
}

static uint32_t rnd = 12345;

static double noise(void)               /* uniform -1..1; RMS 0.577 */
{
    rnd = rnd * 1103515245u + 12345u;
    return ((int)(rnd >> 8 & 0xFFFF) - 32768) / 32768.0;
}

static void clear(void)
{
    len = 0;
}

/* a tone pair (f 0: none) of @ms; amplitudes in sample units */
static void pair(double f1, double a1, double f2, double a2, int ms)
{
    int n = ms * RATE / 1000;
    static double ph1 = 0.3, ph2 = 1.1;

    for (int i = 0; i < n && len < MAXN; i++, len++) {
        acc[len] = 0;
        if (f1 > 0)
            acc[len] += a1 * my_sin(ph1);
        if (f2 > 0)
            acc[len] += a2 * my_sin(ph2);
        ph1 += 2 * PI * f1 / RATE;
        ph2 += 2 * PI * f2 / RATE;
        if (ph1 > PI)
            ph1 -= 2 * PI;
        if (ph2 > PI)
            ph2 -= 2 * PI;
    }
}

static void silence(int ms)
{
    pair(0, 0, 0, 0, ms);
}

static void key(char k, double a, int ms)
{
    int i = 0;

    while (keymap[i] != k)
        i++;
    pair(rows[i / 4], a, cols[i % 4], a, ms);
}

static void add_noise(double rms)
{
    for (int i = 0; i < len; i++)
        acc[i] += rms / 0.577 * noise();
}

/* the sound through the receiver: the digits it gave */
static const char *run(void)
{
    static char out[64];
    struct dtmf_det d;
    int n = 0;

    dtmf_det_init(&d);
    for (int i = 0; i < len; i++) {
        double v = acc[i];
        int c;

        buf[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        c = dtmf_det_put(&d, buf[i]);
        if (c && n < (int)sizeof out - 1)
            out[n++] = (char)c;
    }
    out[n] = 0;
    return out;
}

static void test_all_keys(void)
{
    clear();
    for (int i = 0; i < 16; i++) {
        key(keymap[i], 6000, 100);
        silence(100);
    }
    CHECK_STR(run(), keymap);
    clear();                            /* loud, and quiet */
    key('5', 16000, 80);
    silence(80);
    key('9', 300, 80);
    silence(80);
    CHECK_STR(run(), "59");
    clear();                            /* under the level */
    key('5', 60, 200);
    CHECK_STR(run(), "");
}

static void test_times(void)
{
    clear();
    key('1', 6000, 20);                 /* too short */
    silence(200);
    CHECK_STR(run(), "");
    clear();
    key('1', 6000, 50);
    silence(200);
    CHECK_STR(run(), "1");
    clear();                            /* held long: once */
    key('7', 6000, 2000);
    silence(100);
    CHECK_STR(run(), "7");
    clear();                            /* the same key twice, 60 ms apart */
    key('5', 6000, 80);
    silence(60);
    key('5', 6000, 80);
    silence(100);
    CHECK_STR(run(), "55");
    clear();                            /* a 10 ms drop-out (the phase jumping): still one */
    key('5', 6000, 80);
    silence(10);
    key('5', 6000, 80);
    silence(100);
    CHECK_STR(run(), "5");
    clear();                            /* 40 ms apart: twice */
    key('5', 6000, 60);
    silence(40);
    key('5', 6000, 60);
    silence(100);
    CHECK_STR(run(), "55");
    clear();                            /* a gap of noise (squelch open), not silence */
    key('8', 6000, 80);
    silence(80);
    key('8', 6000, 80);
    silence(100);
    add_noise(600);
    CHECK_STR(run(), "88");
    clear();                            /* one key straight to another */
    key('3', 6000, 80);
    key('6', 6000, 80);
    silence(100);
    CHECK_STR(run(), "36");
}

static void test_twist(void)
{
    double a = 5000;

    clear();                            /* column 4 dB over: fine */
    pair(852, a, 1336, a * my_pow10(4), 100);
    silence(100);
    pair(852, a, 1336, a * my_pow10(-4), 100);  /* row 4 dB over: fine */
    silence(100);
    CHECK_STR(run(), "88");
    clear();
    pair(852, a, 1336, a * my_pow10(10), 100);  /* column 10 dB over */
    silence(100);
    pair(852, a * my_pow10(8), 1336, a, 100);   /* row 8 dB over */
    silence(100);
    CHECK_STR(run(), "");
}

static void test_tones(void)
{
    clear();                            /* one tone, either group */
    pair(697, 6000, 0, 0, 200);
    silence(100);
    pair(0, 0, 1477, 6000, 200);
    silence(100);
    CHECK_STR(run(), "");
    clear();                            /* 1 % off, both ways */
    pair(697 * 1.01, 6000, 1633 * 1.01, 6000, 100);
    silence(100);
    pair(941 * 0.99, 6000, 1209 * 0.99, 6000, 100);
    silence(100);
    CHECK_STR(run(), "A*");
    clear();                            /* between two rows, between two columns */
    pair(733, 6000, 1209, 6000, 200);
    silence(100);
    pair(852, 6000, 1406, 6000, 200);
    silence(100);
    CHECK_STR(run(), "");
    clear();                            /* two more tones as loud: not a pair */
    pair(770, 6000, 1336, 6000, 200);
    for (int i = len - 200 * RATE / 1000, k = 0; i < len; i++, k++)
        acc[i] += 6000 * my_sin(2 * PI * 2100 / RATE * (k % 80))      /* 2100 Hz: 21 cycles in 80 */
                + 6000 * my_sin(2 * PI * 500 / RATE * (k % 16));      /* 500 Hz: 1 in 16 */
    silence(100);
    CHECK_STR(run(), "");
}

static void test_noise(void)
{
    clear();                            /* noise alone, loud */
    silence(5000);
    add_noise(4000);
    CHECK_STR(run(), "");
    clear();                            /* digits about 12 dB over the noise */
    silence(200);
    key('4', 4000, 100);
    silence(100);
    key('2', 4000, 100);
    silence(100);
    key('#', 4000, 100);
    silence(200);
    add_noise(1000);
    CHECK_STR(run(), "42#");
}

/* a voice: a pulse train (the glottis) through three resonators (the
 * formants), its pitch and vowels moving; @f0_fixed > 0 holds the pitch */
static void voice(int ms, double f0_fixed)
{
    static const double formants[5][3] = {
        { 730, 1090, 2440 }, { 270, 2290, 3010 }, { 530, 1840, 2480 }, { 570, 840, 2410 }, { 300, 870, 2240 },
    };
    double y1[3] = { 0 }, y2[3] = { 0 }, phase = 0;
    int n = ms * RATE / 1000;

    for (int i = 0; i < n && len < MAXN; i++, len++) {
        double t = (double)i / RATE;
        double f0 = f0_fixed > 0 ? f0_fixed : 140 + 50 * my_sin(2 * PI * 1.3 * t);
        const double *f = formants[(i / (RATE / 4)) % 5];      /* a vowel every 250 ms */
        double x, v = 0;

        phase += f0 / RATE;
        x = phase >= 1 ? (phase -= 1, 1.0) : 0.0;              /* a pulse a period */
        x += 0.01 * noise();
        for (int k = 0; k < 3; k++) {
            /* a two-pole resonator, 80 Hz wide */
            double r = 1 - PI * 80 / RATE, w = 2 * PI * f[k] / RATE;
            double c = 2 * r * my_sin(w + PI / 2), y = x + c * y1[k] - r * r * y2[k];

            y2[k] = y1[k];
            y1[k] = y;
            v += y;
        }
        acc[len] = 900 * v;
    }
}

static void test_talk_off(void)
{
    clear();
    voice(10000, 0);
    CHECK_STR(run(), "");
    clear();                            /* a pitch whose 4th and 7th harmonics sit on 1's tones */
    voice(4000, 697.0 / 4);
    CHECK_STR(run(), "");
    clear();                            /* a digit after the talk still heard */
    voice(2000, 0);
    silence(100);
    key('9', 6000, 100);
    silence(100);
    CHECK_STR(run(), "9");
}

static void test_block(void)
{
    int64_t pw[8] = { 0 };

    CHECK_EQ(dtmf_det_block(pw, 0, DTMF_DET_N), 0);
    pw[2] = pw[6] = 1000000000000LL;    /* 852 + 1477: '9', the energy a pure pair's */
    CHECK_EQ(dtmf_det_block(pw, 2 * pw[2] * 2 / DTMF_DET_N, DTMF_DET_N), '9');
    CHECK_EQ(dtmf_det_block(pw, 2 * pw[2] * 2 / DTMF_DET_N * 4, DTMF_DET_N), 0);   /* most of it elsewhere */
    CHECK_EQ(dtmf_det_block(pw, 0, 0), 0);
}

int main(void)
{
    test_block();
    test_all_keys();
    test_times();
    test_twist();
    test_tones();
    test_noise();
    test_talk_off();
    return check_done("test_dtmf_det");
}
