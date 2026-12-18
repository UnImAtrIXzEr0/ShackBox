/* dsb_isb: the SHARC's DSB and ISB receive machines (src/dsp/dsb.c,
 * isb.c; docs/DSB_ISB.md) on the host in float32, as the SHARC computes
 * them, fed with synthetic signals as the FPGA's IQ frames carry them
 * (rx_iq(): I - jQ, 24 bits left-justified).
 *
 *   DSB: a DSB-SC signal (a tone on a suppressed carrier) with the
 *     transmitter's phase anywhere and the tuning a few Hz off: the tone
 *     comes out at its own frequency, steady (the Costas loop holds the
 *     phase: no fading), with no carrier (no DC, nothing at the tuning
 *     error); and it would fade without the loop (a bare product
 *     detector at 90 degrees gives nothing). The filter: +-3 kHz passes,
 *     4.5 kHz and up 70 dB down.
 *   ISB: an upper-sideband tone heard in the upper side alone, 30 dB and
 *     more (in fact some 80) down in the lower; the same the other way;
 *     two programmes at once each in its own side; the passband 300 ..
 *     3000 Hz flat, 70 dB down by 3.6 kHz; RX_ISB mixes the two.
 * The AGC off (the 23 word's 0) for the levels; on for the steady test.
 * The figures are printed. */
#include "host.h"
#include <math.h>
#include <stdio.h>
#include "../dsp/filt.c"
#include "../dsp/agc.c"
#include "../dsp/dsb.c"
#include "../dsp/isb.c"

#define RATE 48000.0
#define AMP 0.25                        /* the carrier's (or sideband's) amplitude, of full scale */

static double db(double x)
{
    return 20.0 * log10(x + 1e-30);
}

/* the frame for baseband sample x + jy: rx_iq() takes I - jQ */
static void frame_of(double x, double y, struct rx_frame *f)
{
    f->i = (int)(x * 2147483648.0) & (int)0xFFFFFF00;
    f->q = (int)(-y * 2147483648.0) & (int)0xFFFFFF00;
    f->fm = f->fm1 = 0;
}

static struct rx_setup setup_of(int mode, float lo, float hi, float agc_s)
{
    struct rx_setup s;

    s.mode = mode;
    s.lo = lo;
    s.hi = hi;
    s.bfo = 0.0f;
    s.agc_s = agc_s;
    s.shape = LP_SHARP;
    return s;
}

/* a signal: the baseband sample at n */
typedef void (*signal_fn)(int n, double *x, double *y);

/* the output's amplitude at @hz (a DFT bin over n samples from @from on),
 * and its mean (DC) */
struct meas {
    double amp, dc, rms;
};

static struct meas run(const struct rx_machine *m, const struct rx_setup *s, signal_fn sig,
                       int total, int from, double hz, float *out_u, float *out_l)
{
    struct meas r = { 0.0, 0.0, 0.0 };
    double re = 0.0, im = 0.0, sum = 0.0, sq = 0.0, sre_u = 0.0, sim_u = 0.0, sre_l = 0.0, sim_l = 0.0;
    int n;

    m->reset(s);
    for (n = 0; n < total; n++) {
        struct rx_frame f;
        double x, y, ph;
        float a;

        sig(n, &x, &y);
        frame_of(x, y, &f);
        a = m->frame(&f);
        if (n >= from) {
            ph = 2.0 * M_PI * hz * n / RATE;
            re += a * cos(ph);
            im -= a * sin(ph);
            sum += a;
            sq += (double)a * a;
            if (out_u) {
                float u, l;

                isb_side(&u, &l);
                sre_u += u * cos(ph);
                sim_u -= u * sin(ph);
                sre_l += l * cos(ph);
                sim_l -= l * sin(ph);
            }
        }
    }
    n = total - from;
    r.amp = 2.0 * sqrt(re * re + im * im) / n;
    r.dc = sum / n;
    r.rms = sqrt(sq / n);
    if (out_u) {
        *out_u = (float)(2.0 * sqrt(sre_u * sre_u + sim_u * sim_u) / n);
        *out_l = (float)(2.0 * sqrt(sre_l * sre_l + sim_l * sim_l) / n);
    }
    return r;
}

/* ------------------------------------------------------------ DSB */

/* the DSB-SC signal: AMP cos(2 pi fm t) on a carrier df Hz from the tuning, phase p0 */
static double g_fm, g_df, g_p0;

static void dsb_sig(int n, double *x, double *y)
{
    double t = n / RATE, m = AMP * cos(2.0 * M_PI * g_fm * t), p = 2.0 * M_PI * g_df * t + g_p0;

    *x = m * cos(p);
    *y = m * sin(p);
}

static void dsb_demod(void)
{
    static const struct { double fm, df, p0; } c[] = {
        { 1000.0, 0.0, 0.0 }, { 1000.0, 0.0, 1.5707963 }, { 1000.0, 0.0, 2.5 },
        { 700.0, 3.0, 1.0 }, { 1800.0, -5.0, -2.0 }, { 2500.0, 8.0, 0.4 }, { 400.0, 20.0, 3.0 },
    };
    struct rx_setup s = setup_of(RX_DSB, -3000.0f, 3000.0f, 0.0f);
    unsigned i;

    for (i = 0; i < sizeof c / sizeof c[0]; i++) {
        struct meas m, d;

        g_fm = c[i].fm, g_df = c[i].df, g_p0 = c[i].p0;
        /* 1 s to lock, then 0.5 s measured */
        m = run(&rx_dsb, &s, dsb_sig, 72000, 48000, g_fm, 0, 0);
        d = run(&rx_dsb, &s, dsb_sig, 72000, 48000, fabs(g_df) > 0.5 ? fabs(g_df) : 0.0, 0, 0);
        printf("DSB tone %.0f Hz, carrier %+.0f Hz off, phase %+.2f: %.2f dB of the "
               "coherent level, DC %.1f dB under the tone, at the tuning error %.1f dB under, "
               "the rest %.1f dB under\n", g_fm, g_df, g_p0, db(m.amp / (2.0 * AMP)),
               db(fabs(m.dc) / m.amp), db(d.amp / m.amp),
               db(sqrt(fabs(m.rms * m.rms - m.amp * m.amp / 2.0)) / m.amp));
        /* the tone, at the level a locked product detector gives (2 AMP:
         * dsb.c's times 2), whatever the phase and the small tuning error */
        CHECK(fabs(db(m.amp / (2.0 * AMP))) < 1.0);
        /* carrier-free: no DC, nothing at the tuning error */
        CHECK(db(fabs(m.dc) / m.amp) < -40.0);
        if (fabs(g_df) > 0.5)
            CHECK(db(d.amp / m.amp) < -40.0);
        /* and nothing else: the tone is all of it (no beat, no fading) */
        CHECK(db(sqrt(fabs(m.rms * m.rms - m.amp * m.amp / 2.0)) / m.amp) < -30.0);
    }
}

/* steady: the tone's level over ten 50 ms windows after the lock, with
 * the AGC on (MID, 2 s) and the carrier 4 Hz off; a bare product detector
 * (Re(z), no loop) would swing from 0 to full twice in each 250 ms */
static void dsb_steady(void)
{
    struct rx_setup s = setup_of(RX_DSB, -3000.0f, 3000.0f, 2.0f);
    double lo = 1e9, hi = -1e9;
    int n, w;

    g_fm = 1200.0, g_df = 4.0, g_p0 = 0.7;
    rx_dsb.reset(&s);
    for (n = 0; n < 48000; n++) {
        struct rx_frame f;
        double x, y;

        dsb_sig(n, &x, &y);
        frame_of(x, y, &f);
        (void)rx_dsb.frame(&f);
    }
    for (w = 0; w < 10; w++) {
        double re = 0.0, im = 0.0, a;

        for (n = 0; n < 2400; n++) {
            struct rx_frame f;
            double x, y, ph;
            int k = 48000 + w * 2400 + n;
            float o;

            dsb_sig(k, &x, &y);
            frame_of(x, y, &f);
            o = rx_dsb.frame(&f);
            ph = 2.0 * M_PI * g_fm * k / RATE;
            re += o * cos(ph);
            im -= o * sin(ph);
        }
        a = db(2.0 * sqrt(re * re + im * im) / 2400.0);
        if (a < lo)
            lo = a;
        if (a > hi)
            hi = a;
    }
    printf("DSB steady (AGC on, 4 Hz off): the tone %.1f .. %.1f dBFS over 0.5 s\n", lo, hi);
    CHECK(hi - lo < 1.0);
    CHECK(hi > -30.0);                  /* and heard: the AGC holds it up */
}

/* speech-like: two tones (500 and 1300 Hz) under a 3 Hz syllable
 * envelope with silences between, in white noise 10 dB under the signal's
 * mean power in 3 kHz, the carrier 7 Hz off: after the first second, the
 * output against the audio sent, correlation above 0.9 (a perfect
 * demodulator's: 0.976, the noise in phase with the carrier alone left;
 * each syllable's sign either way: DSB's 180 degrees are inaudible); and
 * without noise above 0.99 */
static unsigned g_seed;
static double g_noise;

static double gauss(void)
{
    double u = 0.0;
    int k;

    for (k = 0; k < 12; k++) {          /* the sum of twelve uniforms, less 6 */
        g_seed = g_seed * 1103515245u + 12345u;
        u += (g_seed >> 8) / 16777216.0;
    }
    return u - 6.0;
}

static double speech(int n)
{
    double t = n / RATE, env = sin(M_PI * 3.0 * t);

    env = env > 0.0 ? env : 0.0;        /* syllables, then silences as long */
    return AMP * env * (0.6 * cos(2.0 * M_PI * 500.0 * t) + 0.4 * cos(2.0 * M_PI * 1300.0 * t + 1.0));
}

static double dsb_correlation(double noise_db)
{
    struct rx_setup s = setup_of(RX_DSB, -3000.0f, 3000.0f, 0.0f);
    double sxy[48], tot[48], sxx = 0.0, syy = 0.0, p, best = 0.0, sp[64];
    int n, d;

    /* the signal's mean power: AMP^2, the tones' (0.36 + 0.16) / 2, the
     * envelope's 1/4 (half the time a half sine, half silence) */
    p = AMP * AMP * 0.26 * 0.25;
    /* complex noise of variance v per I and Q: 2 v over the 48 kHz, 2 v / 8
     * in the filter's 6 kHz (+-3) */
    g_noise = noise_db > 0.0 ? sqrt(p / pow(10.0, noise_db / 10.0) * 8.0 / 2.0) : 0.0;
    g_seed = 1;
    rx_dsb.reset(&s);
    for (d = 0; d < 48; d++)
        sxy[d] = tot[d] = 0.0;
    for (n = 0; n < 4 * 48000; n++) {
        struct rx_frame f;
        double t = n / RATE, m = speech(n), ph = 2.0 * M_PI * 7.0 * t + 2.0;
        double x = m * cos(ph) + g_noise * gauss(), y = m * sin(ph) + g_noise * gauss();
        float o;

        sp[n & 63] = m;
        frame_of(x, y, &f);
        o = rx_dsb.frame(&f);
        /* after the first second; the filter delays the audio: against
         * each delay d up to 1 ms, the best taken; each syllable's sign
         * its own (the loop may settle either way after a silence) */
        if (n >= 48000) {
            for (d = 0; d < 48; d++)
                sxy[d] += o * sp[(n - d) & 63];
            sxx += (double)o * o;
            syy += m * m;
        }
        if (n % 32000 == 31999)         /* a syllable and its silence: 2/3 s */
            for (d = 0; d < 48; d++) {
                tot[d] += fabs(sxy[d]);
                sxy[d] = 0.0;
            }
    }
    for (d = 0; d < 48; d++)
        if (tot[d] > best)
            best = tot[d];
    return best / sqrt(sxx * syy + 1e-30);
}

static void dsb_speech(void)
{
    double c0 = dsb_correlation(0.0), c10 = dsb_correlation(10.0);

    printf("DSB speech-like, 7 Hz off: correlation with the audio sent %.4f; in noise 10 dB "
           "under, %.4f\n", c0, c10);
    CHECK(c0 > 0.99);
    CHECK(c10 > 0.9);
}

/* the bare product detector the loop replaces, at 90 degrees: nothing */
static void dsb_needs_loop(void)
{
    double re = 0.0, im = 0.0;
    int n;

    g_fm = 1000.0, g_df = 0.0, g_p0 = 1.5707963;
    for (n = 0; n < 48000; n++) {
        double x, y, ph = 2.0 * M_PI * g_fm * n / RATE;

        dsb_sig(n, &x, &y);
        re += 2.0 * x * cos(ph);
        im -= 2.0 * x * sin(ph);
    }
    printf("a bare product detector, 90 degrees off: %.1f dB of the coherent level\n",
           db(2.0 * sqrt(re * re + im * im) / 48000.0 / (2.0 * AMP)));
    CHECK(db(2.0 * sqrt(re * re + im * im) / 48000.0 / (2.0 * AMP)) < -40.0);
}

/* the filter: +-3 kHz (the 20 word radio.c sends): tones inside pass,
 * 4.5 kHz and above (1.5 times the cut-off) 70 dB down */
static void dsb_filter(void)
{
    static const double pass[] = { 300.0, 1500.0, 2500.0 }, stop[] = { 4500.0, 6000.0, 9000.0 };
    struct rx_setup s = setup_of(RX_DSB, -3000.0f, 3000.0f, 0.0f);
    unsigned i;

    g_df = 0.0, g_p0 = 0.3;
    for (i = 0; i < 3; i++) {
        struct meas m;

        g_fm = pass[i];
        m = run(&rx_dsb, &s, dsb_sig, 48000, 24000, g_fm, 0, 0);
        printf("DSB +-3k: %.0f Hz at %+.2f dB\n", g_fm, db(m.amp / (2.0 * AMP)));
        CHECK(fabs(db(m.amp / (2.0 * AMP))) < 1.0);
        g_fm = stop[i];
        m = run(&rx_dsb, &s, dsb_sig, 48000, 24000, g_fm, 0, 0);
        printf("DSB +-3k: %.0f Hz at %.1f dB\n", g_fm, db(m.amp / (2.0 * AMP)));
        CHECK(db(m.amp / (2.0 * AMP)) < -70.0);
    }
}

/* ------------------------------------------------------------ ISB */

/* tones: an upper-sideband tone of audio fu (0: none), a lower one of fl */
static double g_fu, g_fl;

static void isb_sig(int n, double *x, double *y)
{
    double t = n / RATE;

    *x = *y = 0.0;
    if (g_fu > 0.0) {
        *x += AMP * cos(2.0 * M_PI * g_fu * t);
        *y += AMP * sin(2.0 * M_PI * g_fu * t);
    }
    if (g_fl > 0.0) {                   /* the lower side: below the carrier */
        *x += AMP * cos(2.0 * M_PI * g_fl * t + 0.6);
        *y -= AMP * sin(2.0 * M_PI * g_fl * t + 0.6);
    }
}

/* the two sides' levels, dB of a full tone (2 AMP, as SSB's), for one
 * tone at @hz on the upper side (@upper) or the lower */
static void isb_levels(double hz, int upper, double *u, double *l)
{
    struct rx_setup s = setup_of(RX_ISB, 300.0f, 3000.0f, 0.0f);
    float au, al;

    g_fu = upper ? hz : 0.0;
    g_fl = upper ? 0.0 : hz;
    (void)run(&rx_isb, &s, isb_sig, 24000, 12000, hz, &au, &al);
    *u = db(au / (2.0 * AMP));
    *l = db(al / (2.0 * AMP));
}

static void isb_separation(void)
{
    static const double tones[] = { 400.0, 1000.0, 1650.0, 2800.0 };
    unsigned i;

    for (i = 0; i < sizeof tones / sizeof tones[0]; i++) {
        double u, l, u2, l2;

        isb_levels(tones[i], 1, &u, &l);
        isb_levels(tones[i], 0, &u2, &l2);
        printf("ISB %.0f Hz: on the upper side, upper %+.2f dB, lower %.1f dB; on the lower, "
               "lower %+.2f dB, upper %.1f dB\n", tones[i], u, l, l2, u2);
        CHECK(fabs(u) < 1.0);
        CHECK(fabs(l2) < 1.0);
        CHECK(u - l >= 30.0);           /* the requirement */
        CHECK(l2 - u2 >= 30.0);
        CHECK(u - l >= 70.0);           /* what the Weaver filter gives */
        CHECK(l2 - u2 >= 70.0);
    }
}

/* the passband, each side: flat from 400 to 2800 Hz, 70 dB down at 3.6
 * kHz and beyond (1.44 half-widths from the centre) */
static void isb_filter(void)
{
    static const double stop[] = { 3600.0, 4500.0, 7000.0 };
    unsigned i;

    for (i = 0; i < sizeof stop / sizeof stop[0]; i++) {
        double u, l, u2, l2;

        isb_levels(stop[i], 1, &u, &l);
        isb_levels(stop[i], 0, &u2, &l2);
        printf("ISB %.0f Hz: upper %.1f dB, lower %.1f dB\n", stop[i], u, l2);
        CHECK(u < -70.0);
        CHECK(l2 < -70.0);
    }
}

/* two programmes at once, 700 Hz upper and 1900 Hz lower: each heard in
 * its own side and as the mode code says: RX_ISB_U the upper alone,
 * RX_ISB_L the lower, RX_ISB both at half */
static void isb_listen(void)
{
    static const int codes[] = { RX_ISB_U, RX_ISB_L, RX_ISB };
    unsigned i;

    g_fu = 700.0, g_fl = 1900.0;
    for (i = 0; i < 3; i++) {
        struct rx_setup s = setup_of(codes[i], 300.0f, 3000.0f, 0.0f);
        struct meas a = run(&rx_isb, &s, isb_sig, 24000, 12000, 700.0, 0, 0);
        struct meas b = run(&rx_isb, &s, isb_sig, 24000, 12000, 1900.0, 0, 0);
        double da = db(a.amp / (2.0 * AMP)), dbb = db(b.amp / (2.0 * AMP));

        printf("ISB listen %s: 700 Hz (upper) %.1f dB, 1900 Hz (lower) %.1f dB\n",
               codes[i] == RX_ISB_U ? "USB" : codes[i] == RX_ISB_L ? "LSB" : "both", da, dbb);
        if (codes[i] == RX_ISB_U) {
            CHECK(fabs(da) < 1.0);
            CHECK(dbb < -70.0);
        } else if (codes[i] == RX_ISB_L) {
            CHECK(fabs(dbb) < 1.0);
            CHECK(da < -70.0);
        } else {
            CHECK(fabs(da + 6.02) < 1.0);
            CHECK(fabs(dbb + 6.02) < 1.0);
        }
    }
}

int main(void)
{
    dsb_demod();
    dsb_steady();
    dsb_speech();
    dsb_needs_loop();
    dsb_filter();
    isb_separation();
    isb_filter();
    isb_listen();
    return check_done("test_dsb_isb");
}
