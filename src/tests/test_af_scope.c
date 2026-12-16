/* af_scope.c: the AUDIO page's levels, columns, scale and trigger */
#include "host.h"
#include "../app/af_scope.c"
#include "../app/audio_spec.c"

/* sin without libm (as test_audio_spec.c) */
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

static int16_t x[2048];
static int16_t d[AUDIO_SPEC_N / 2];

static void tone(int n, double hz, double amp, double phase)
{
    for (int i = 0; i < n; i++)
        x[i] = (int16_t)(amp * sine(2 * 3.14159265358979323846 * hz * i / 16000.0 + phase));
}

static int near(int a, int b, int by)
{
    return a - b <= by && b - a <= by;
}

int main(void)
{
    int peak, rms, n;
    int16_t cols[128], db[256];

    /* 100 log10 */
    CHECK_EQ(af_db10(0), 0);
    CHECK_EQ(af_db10(1), 0);
    CHECK_EQ(af_db10(10), 100);
    CHECK_EQ(af_db10(100), 200);
    CHECK_EQ(af_db10(2), 30);
    CHECK_EQ(af_db10(1000000), 600);
    CHECK_EQ(af_db10(1ull << 30), 903);
    CHECK_EQ(af_db10(3), 48);                            /* 4.77 dB */
    CHECK(near(af_db10(0xFFFFFFFFFFFFFFFFull), 1927, 1));

    /* levels: a full-scale sine, a tenth of it, silence, one sample */
    tone(1600, 1000, 32767, 0.3);
    af_level(x, 1600, &peak, &rms);
    CHECK(near(peak, 0, 1));
    CHECK(near(rms, -30, 1));
    tone(1600, 1000, 3277, 0.3);
    af_level(x, 1600, &peak, &rms);
    CHECK(near(peak, -200, 1));
    CHECK(near(rms, -230, 1));
    tone(1600, 0, 0, 0);
    af_level(x, 1600, &peak, &rms);
    CHECK_EQ(peak, AF_SILENT);
    CHECK_EQ(rms, AF_SILENT);
    x[5] = -32768;
    af_level(x, 1600, &peak, &rms);
    CHECK_EQ(peak, 0);
    CHECK(rms < -300);
    af_level(x, 0, &peak, &rms);
    CHECK_EQ(peak, AF_SILENT);

    /* the spectrum in dBFS: a full-scale 1 kHz tone at 0 (to a dB), a
     * hundredth of it at -40, in its column at 4 and 8 kHz wide */
    tone(AUDIO_SPEC_N, 1000, 32767, 0);
    audio_spec(x, d, 256);
    af_columns(d, 128, 128, cols);
    CHECK(near(cols[32], 0, 10));
    for (n = 0; n < 128; n++)
        CHECK(n == 32 || cols[n] <= cols[32]);
    af_columns(d, 256, 128, cols);
    CHECK(near(cols[16], 0, 10));
    tone(AUDIO_SPEC_N, 1000, 327.67, 0);
    audio_spec(x, d, 256);
    af_columns(d, 128, 128, cols);
    CHECK(near(cols[32], -400, 10));
    /* a column the highest of its bins */
    for (n = 0; n < 256; n++)
        db[n] = (int16_t)(AF_SPEC_FS + n);
    af_columns(db, 256, 128, cols);
    CHECK_EQ(cols[0], 1);
    CHECK_EQ(cols[127], 255);
    af_columns(db, 128, 128, cols);
    CHECK_EQ(cols[5], 5);

    /* the scale: 0 dBFS at the top, -60 at the bottom, clipped */
    CHECK_EQ(af_row(0, 0, 600, 61), 0);
    CHECK_EQ(af_row(50, 0, 600, 61), 0);
    CHECK_EQ(af_row(-300, 0, 600, 61), 30);
    CHECK_EQ(af_row(-600, 0, 600, 61), 60);
    CHECK_EQ(af_row(-999, 0, 600, 61), 60);
    CHECK_EQ(af_row(-300, -200, 600, 61), 10);

    /* the trigger: a rising zero crossing with room after it */
    tone(2048, 500, 10000, 0);          /* 32 samples a cycle, rising at 0, 32, 64 .. */
    n = af_trigger(x, 2048, 400, 100);
    CHECK(n <= 2048 - 400);
    CHECK(n > 2048 - 400 - 33);
    CHECK(x[n - 1] < 0 && x[n] >= 0);
    tone(2048, 500, 50, 0);             /* under the threshold: free running */
    CHECK_EQ(af_trigger(x, 2048, 400, 100), 2048 - 400);
    tone(2048, 0, 0, 0);
    CHECK_EQ(af_trigger(x, 2048, 400, 100), 2048 - 400);
    CHECK_EQ(af_trigger(x, 100, 400, 100), 0);          /* not enough: from the start */

    return check_done("test_af_scope");
}
