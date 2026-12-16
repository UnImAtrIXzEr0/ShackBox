/* dig_half.c: 16 to 8 kHz, the band kept, what would fold back gone */
#include "host.h"
#include "../app/dig_half.c"

/* sin without libm, as test_audio_spec.c */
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

/* a tone of @hz through it: the largest output after the filter is full */
static int through(double hz, double amp, int *outs)
{
    struct dig_half h;
    int16_t y;
    int big = 0;

    dig_half_reset(&h);
    *outs = 0;
    for (int i = 0; i < 4000; i++) {
        int16_t x = (int16_t)(amp * sine(2 * 3.14159265358979323846 * hz * i / 16000.0));

        if (dig_half_put(&h, x, &y)) {
            ++*outs;
            if (i > 2 * DIG_HALF_LEN && (y > big || -y > big))
                big = y < 0 ? -y : y;
        }
    }
    return big;
}

int main(void)
{
    struct dig_half h;
    int16_t y = 0;
    int n, a;

    /* the passband: CW's pitches, RTTY's tones up to 2125 + 850 Hz */
    a = through(700, 10000, &n);
    CHECK_EQ(n, 2000);
    CHECK(a > 9950 && a < 10050);
    a = through(2975, 10000, &n);
    CHECK(a > 9900 && a < 10050);
    a = through(300, 20000, &n);
    CHECK(a > 19900 && a < 20100);
    /* folding back into it: 50 dB or more down */
    CHECK(through(5000, 10000, &n) < 32);
    CHECK(through(6000, 10000, &n) < 32);
    CHECK(through(7300, 10000, &n) < 32);
    /* full scale, either way, without wrapping round */
    dig_half_reset(&h);
    for (int i = 0; i < 200; i++)
        dig_half_put(&h, i & 1 ? 32767 : -32768, &y);
    CHECK(y > -100 && y < 100);         /* 8 kHz: nothing */
    for (int i = 0; i < 200; i++)
        dig_half_put(&h, -32768, &y);
    CHECK(y <= -32760);
    for (int i = 0; i < 200; i++)
        dig_half_put(&h, 32767, &y);
    CHECK(y >= 32760);
    /* an impulse: the taps, every second one */
    dig_half_reset(&h);
    n = 0;
    for (int i = 0; i < 2 * DIG_HALF_LEN; i++)
        if (dig_half_put(&h, i == 0 ? 32767 : 0, &y))
            n += y;
    CHECK(n > 16370 && n < 16400);      /* half of it each phase */
    return check_done("test_dig_half");
}
