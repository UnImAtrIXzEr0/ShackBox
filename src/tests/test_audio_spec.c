/* audio_spec.c: tones land in their bins, levels in dB */
#include "host.h"
#include "../app/audio_spec.c"

/* sin without libm (the host tests link none): Taylor, after folding into
 * -pi..pi */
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

static int16_t x[AUDIO_SPEC_N];
static int16_t d[AUDIO_SPEC_N / 2];

static void tone(double hz, double amp)
{
    for (int i = 0; i < AUDIO_SPEC_N; i++)
        x[i] = (int16_t)(amp * sine(2 * 3.14159265358979323846 * hz * i / 16000.0));
}

static int peak(void)
{
    int k = 0;

    for (int i = 1; i < AUDIO_SPEC_N / 2; i++)
        if (d[i] > d[k])
            k = i;
    return k;
}

int main(void)
{
    int16_t loud, quiet;

    /* nothing: nothing */
    audio_spec(x, d, AUDIO_SPEC_N / 2);
    CHECK_EQ(d[10], 0);

    /* 31.25 Hz a bin */
    tone(1000, 10000);
    audio_spec(x, d, AUDIO_SPEC_N / 2);
    CHECK_EQ(peak(), 32);
    loud = d[32];
    CHECK(d[32] - d[60] > 300);          /* a tone stands 30 dB over the bins away from it */
    tone(1500, 10000);
    audio_spec(x, d, AUDIO_SPEC_N / 2);
    CHECK_EQ(peak(), 48);
    tone(2968.75, 10000);
    audio_spec(x, d, AUDIO_SPEC_N / 2);
    CHECK_EQ(peak(), 95);

    /* a tenth of the amplitude: 20 dB down (to a dB) */
    tone(1000, 1000);
    audio_spec(x, d, AUDIO_SPEC_N / 2);
    quiet = d[32];
    CHECK(loud - quiet >= 190 && loud - quiet <= 210);

    /* full scale: no overflow, still the right bin */
    tone(1000, 32767);
    audio_spec(x, d, AUDIO_SPEC_N / 2);
    CHECK_EQ(peak(), 32);
    CHECK(d[32] > loud);

    /* fewer bins asked: only those written */
    d[50] = 1234;
    audio_spec(x, d, 40);
    CHECK_EQ(d[50], 1234);

    return check_done("test_audio_spec");
}
