/* wspr_slot.c: the slots, 16 to 12 kHz, the spots kept, distance and bearing */
#include "host.h"
#include "../app/wspr_slot.c"

/* a tone's amplitude in @y (n samples) at cos/sin @c, @s of its step:
 * 2 |sum y e^-jwn| / n */
static double tone(const int16_t *y, int n, double c, double s)
{
    double re = 0, im = 0, pr = 1, pi = 0, a;

    for (int i = 0; i < n; i++) {
        double t = pr * c - pi * s;

        re += y[i] * pr;
        im -= y[i] * pi;
        pi = pr * s + pi * c;
        pr = t;
    }
    a = (re * re + im * im) * 4 / ((double)n * n);
    return a;                           /* squared: no sqrt without libm */
}

/* @n samples of a 16 kHz tone (cos/sin of its step), amplitude @amp, through
 * the converter; the 12 kHz samples out */
static int convert(double c, double s, double amp, int16_t *out, int n)
{
    struct wspr_rs r;
    double pr = 1, pi = 0;
    int m = 0;

    wspr_rs_reset(&r);
    for (int i = 0; i < n; i++) {
        double t = pr * c - pi * s;
        int16_t y;

        if (wspr_rs_put(&r, (int16_t)(amp * pi), &y))
            out[m++] = y;
        pi = pr * s + pi * c;
        pr = t;
    }
    return m;
}

static void check_path(const char *a, const char *b, int km, int deg)
{
    int32_t k = -2;
    int d = -2;

    CHECK_EQ(wspr_path(a, b, &k, &d), 0);
    CHECK(k >= km - 1 && k <= km + 1);
    CHECK(d >= deg - 1 && d <= deg + 1);
    if (!(k >= km - 1 && k <= km + 1 && d >= deg - 1 && d <= deg + 1))
        CHECK_EQ(k * 1000 + d, km * 1000 + deg);       /* what it gave */
}

/* where a spot goes on the waterfall, and for how long */
static void test_spot_marks(void)
{
    struct wspr_spot x = { .freq_dhz = 14980 };     /* lowest tone 1498.0 Hz */
    int32_t t = 12 * 3600000;

    CHECK_EQ(wspr_spot_hz(&x), 1500);               /* 1498 + 2.2, rounded */
    x.freq_dhz = 14000;
    CHECK_EQ(wspr_spot_hz(&x), 1402);
    x.freq_dhz = 14003;
    CHECK_EQ(wspr_spot_hz(&x), 1403);               /* 1400.3 + 2.2 = 1402.5: up */

    CHECK(wspr_recent(43200, t + 130000));          /* 12:00 slot, decoded at 12:02:10 */
    CHECK(wspr_recent(43200, t + 359999));
    CHECK(!wspr_recent(43200, t + 360000));         /* 12:06: gone */
    CHECK(!wspr_recent(43200, -1));                 /* no time */
    CHECK(wspr_recent(86280, 100000));              /* 23:58, now 00:01:40 */
    CHECK(!wspr_recent(86280, 240000));
    CHECK(!wspr_recent(43320, t));                  /* a slot not begun yet */
}

int main(void)
{
    test_spot_marks();
    static int16_t y[13000];
    int n;

    /* the slots start on the even minutes; joined in their first 6 s */
    CHECK_EQ(wspr_slot_late(-1), -1);
    CHECK_EQ(wspr_slot_late(0), 0);
    CHECK_EQ(wspr_slot_late(120000 * 9 + 2500), 2500);
    CHECK_EQ(wspr_slot_late(120000 * 9 + 6000), 6000);
    CHECK_EQ(wspr_slot_late(120000 * 9 + 6001), -1);
    CHECK_EQ(wspr_slot_late(60000), -1);                         /* an odd minute */
    CHECK_EQ(wspr_slot_late(86400000 - 1), -1);
    CHECK_EQ(wspr_slot_wait_s(-1), -1);
    CHECK_EQ(wspr_slot_wait_s(119000), 1);
    CHECK_EQ(wspr_slot_wait_s(60000), 60);
    CHECK_EQ(wspr_slot_wait_s(86400000 - 1), 1);

    /* 16 to 12 kHz: three out for four in */
    n = convert(0.8314696123025452, 0.5555702330196022, 10000, y, 16000);
    CHECK_EQ(n, 12000);
    /* 1500 Hz through at its level (within 0.1 dB) */
    {
        double a = tone(y + 120, 11880, 0.7071067811865476, 0.7071067811865475);

        CHECK(a > 10000.0 * 10000 * 0.977 && a < 10000.0 * 10000 * 1.023);
    }
    /* 2500 Hz through, and nothing of it at 1500 Hz (its image at 13.5 kHz) */
    n = convert(0.5555702330196023, 0.8314696123025452, 10000, y, 16000);
    CHECK(tone(y + 120, 11880, 0.25881904510252074, 0.9659258262890683) > 10000.0 * 10000 * 0.97);
    CHECK(tone(y + 120, 11880, 0.7071067811865476, 0.7071067811865475) < 3.0 * 3.0);   /* 70 dB down */
    /* 5500 Hz (its image at 10.5 kHz): nothing at 1500 Hz either */
    n = convert(-0.555570233019602, 0.8314696123025455, 10000, y, 16000);
    CHECK(tone(y + 120, 11880, 0.7071067811865476, 0.7071067811865475) < 3.0 * 3.0);
    /* full scale: clipped, not wrapped */
    {
        struct wspr_rs r;
        int16_t o = 0, lo = 0;

        wspr_rs_reset(&r);
        for (int i = 0; i < 400; i++)
            if (wspr_rs_put(&r, 32767, &o) && i > 40 && o < 32000)
                lo = o;
        CHECK_EQ(lo, 0);
        CHECK(o >= 32700);
        wspr_rs_reset(&r);
        for (int i = 0; i < 400; i++)
            if (wspr_rs_put(&r, -32768, &o) && i > 40 && o > -32000)
                lo = o;
        CHECK_EQ(lo, 0);
        CHECK(o <= -32700);
    }

    /* the spots: heard again in a later slot counts; the oldest go */
    {
        struct wspr_spots l = { 0 };
        struct wspr_spot a = { .call = "W1BAW", .grid = "FN42", .dbm = 37 }, b = { .call = "K1JT", .grid = "FN20", .dbm = 30 }, g;

        CHECK_EQ(wspr_spots_get(&l, 0, &g), -1);
        a.slot_s = 0;
        wspr_spots_put(&l, &a);
        CHECK_EQ(a.heard, 1);
        b.slot_s = 0;
        wspr_spots_put(&l, &b);
        a.slot_s = 120;
        wspr_spots_put(&l, &a);
        CHECK_EQ(a.heard, 2);
        a.slot_s = 120;                 /* the same slot again: not a repeat */
        wspr_spots_put(&l, &a);
        CHECK_EQ(a.heard, 2);
        a.slot_s = 240;
        a.dbm = 33;                     /* another power: another message */
        wspr_spots_put(&l, &a);
        CHECK_EQ(a.heard, 1);
        a.dbm = 37;
        a.slot_s = 360;
        wspr_spots_put(&l, &a);
        CHECK_EQ(a.heard, 3);
        CHECK_EQ(wspr_spots_get(&l, 1, &g), 0);
        CHECK(host_same(g.call, "K1JT"));
        CHECK(host_same(g.grid, "FN20"));
        for (int i = 0; i < WSPR_SPOTS + 2; i++) {
            b.slot_s = 1000 + (uint32_t)i * 120;
            wspr_spots_put(&l, &b);
        }
        CHECK_EQ(b.heard, WSPR_SPOTS + 2 + 1);
        CHECK_EQ(l.seq, 6u + WSPR_SPOTS + 2);
        CHECK_EQ(wspr_spots_get(&l, l.seq - WSPR_SPOTS - 1, &g), -1);
        CHECK_EQ(wspr_spots_get(&l, l.seq - WSPR_SPOTS, &g), 0);
        CHECK_EQ(wspr_spots_get(&l, l.seq, &g), -1);
        /* the first W1BAW gone: heard again, counted from the K1JT-only list */
        a.slot_s = 50000;
        wspr_spots_put(&l, &a);
        CHECK_EQ(a.heard, 1);
    }

    /* locators: the square's middle, the subsquare's; not one */
    {
        int32_t la = 0, lo = 0;

        CHECK_EQ(wspr_grid_pos("FN41", &la, &lo), 0);
        CHECK_EQ(la, 41500000);
        CHECK_EQ(lo, -71000000);
        CHECK_EQ(wspr_grid_pos("fn41HL", &la, &lo), 0);
        CHECK(la >= 41479166 && la <= 41479167);
        CHECK_EQ(lo, -71375000);
        CHECK_EQ(wspr_grid_pos("RR99xx", &la, &lo), 0);
        CHECK_EQ(wspr_grid_pos("SA00", &la, &lo), -1);
        CHECK_EQ(wspr_grid_pos("FNA1", &la, &lo), -1);
        CHECK_EQ(wspr_grid_pos("FN4", &la, &lo), -1);
        CHECK_EQ(wspr_grid_pos("", &la, &lo), -1);
        CHECK_EQ(wspr_grid_pos("FN41y", &la, &lo), -1);
        CHECK_EQ(wspr_grid_pos("FN41a", &la, &lo), -1);
    }
    /* distance and bearing (a sphere of 6371 km: a PC's haversine) */
    check_path("FN41", "JO62", 6117, 48);
    check_path("JO62", "FN41", 6117, 295);
    check_path("FN41", "FN42", 111, 0);
    check_path("FN20", "FN21", 111, 0);
    check_path("FN41hl", "IO91wm", 5344, 52);
    check_path("FN41", "QF56", 16244, 270);
    check_path("FN41", "PM95", 10923, 336);
    check_path("FN41", "KG33", 12553, 106);
    check_path("RE78", "FN41", 14661, 67);
    check_path("AA00", "RR99", 19904, 359);
    {
        int32_t k = -1;
        int d = 0;

        CHECK_EQ(wspr_path("FN41", "FN41", &k, &d), 0);
        CHECK_EQ(k, 0);
        CHECK_EQ(wspr_path("FN41", "ZZ00", &k, &d), -1);
    }
    return check_done("test_wspr_slot");
}
