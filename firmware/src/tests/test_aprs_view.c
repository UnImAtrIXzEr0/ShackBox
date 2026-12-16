/* aprs_view.c: 16 to 24 kHz, the TNC2 path, ages, bearings, scales, order */
#include "host.h"
#include "../app/aprs_view.c"

/* sin for the checks, no libm: x reduced to -pi..pi, Taylor to x^15 */
static double t_sin(double x)
{
    const double pi = 3.14159265358979323846;
    double s = 0, term;

    while (x > pi)
        x -= 2 * pi;
    while (x < -pi)
        x += 2 * pi;
    term = x;
    for (int k = 1; k < 16; k += 2) {
        s += term;
        term *= -x * x / ((k + 1) * (k + 2));
    }
    return s;
}

static void check_up(void)
{
    static struct aprs_up u;
    static int16_t in[1600], out[2400 + 2];
    const double pi = 3.14159265358979323846;
    int n, worst = 0;

    /* DC: unity */
    aprs_up_init(&u);
    for (int i = 0; i < 100; i++)
        in[i] = 10000;
    n = aprs_up_run(&u, in, 100, out);
    CHECK_EQ(n, 150);
    CHECK_EQ(out[149], 10000);
    CHECK_EQ(out[100], 10000);

    /* 3 out for 2 in, whatever the blocks */
    aprs_up_init(&u);
    n = aprs_up_run(&u, in, 1, out);
    CHECK_EQ(n, 2);
    n = aprs_up_run(&u, in, 1, out);
    CHECK_EQ(n, 1);
    n = aprs_up_run(&u, in, 3, out);
    CHECK_EQ(n, 5);
    n = aprs_up_run(&u, in, 0, out);
    CHECK_EQ(n, 0);

    /* the mark and space tones come out as themselves, 23.5 samples at 48 kHz
     * late (the filter's middle), within 1% of full scale */
    for (int t = 0; t < 2; t++) {
        double hz = t ? 2200.0 : 1200.0;

        aprs_up_init(&u);
        for (int i = 0; i < 1600; i++)
            in[i] = (int16_t)(16000 * t_sin(2 * pi * hz * i / 16000.0));
        n = aprs_up_run(&u, in, 1600, out);
        CHECK_EQ(n, 2400);
        worst = 0;
        for (int j = 100; j < n; j++) {
            double want = 16000 * t_sin(2 * pi * hz * (j - 23.5 / 2) / 24000.0);
            int d = (int)(out[j] - want);

            d = d < 0 ? -d : d;
            if (d > worst)
                worst = d;
        }
        CHECK(worst < 330);
    }
}

static void check_tnc2(void)
{
    char src[APRS_CALL], path[APRS_PATH];
    const char *a = "W1BAW-9>APRS,WIDE1-1,N1ABC-3*,WIDE2*:!4237.14N/07120.83W>car";
    const char *b = "KC1XYZ>APDR16:=4200.00N/07100.00W-home";
    const char *c = "W1BAW-9>APRS,WIDE1-1,WIDE2-1,WIDE3-1,WIDE4-1,WIDE5-1,WIDE6-1,WIDE7-1:>status";

    CHECK_EQ(aprs_tnc2_split(a, (int)strlen(a), src, path), 0);
    CHECK_STR(src, "W1BAW-9");
    CHECK_STR(path, "WIDE1-1,N1ABC-3*,WIDE2*");
    CHECK_EQ(aprs_tnc2_split(b, (int)strlen(b), src, path), 0);
    CHECK_STR(src, "KC1XYZ");
    CHECK_STR(path, "");
    CHECK_EQ(aprs_tnc2_split(c, (int)strlen(c), src, path), 0);   /* cut to fit */
    CHECK_EQ(strlen(path), APRS_PATH - 1);
    CHECK_EQ(aprs_tnc2_split(a, 8, src, path), -1);                 /* cut before the info */
    CHECK_EQ(aprs_tnc2_split("W1BAW", 5, src, path), -1);
    CHECK_EQ(aprs_tnc2_split(">APRS:x", 7, src, path), -1);
    CHECK_EQ(aprs_tnc2_split("ABCDEFGHIJKLM>APRS:x", 20, src, path), -1);
    CHECK_EQ(aprs_tnc2_split("W1BAW:x", 7, src, path), -1);
}

static void check_paths(void)
{
    static struct aprs_paths p;
    const struct aprs_heard *h;
    char call[APRS_CALL];

    CHECK(aprs_paths_get(&p, "W1BAW") == 0);
    aprs_paths_put(&p, "W1BAW", "WIDE1-1", 100);
    aprs_paths_put(&p, "N1ABC", "", 105);
    h = aprs_paths_get(&p, "W1BAW");
    CHECK(h != 0);
    CHECK_STR(h->path, "WIDE1-1");
    CHECK_EQ(h->at, 100);
    CHECK_STR(aprs_paths_get(&p, "N1ABC")->path, "");
    aprs_paths_put(&p, "W1BAW", "N1ABC-3*", 200);            /* replaced, not added */
    h = aprs_paths_get(&p, "W1BAW");
    CHECK_STR(h->path, "N1ABC-3*");
    CHECK_EQ(h->at, 200);
    CHECK(aprs_paths_get(&p, "W1BA") == 0);
    CHECK(aprs_paths_get(&p, "W1BAW-1") == 0);
    /* full: the one put longest ago makes room (N1ABC; W1BAW was put again) */
    for (int i = 0; i < APRS_PATHS - 2; i++) {
        call[0] = 'K', call[1] = (char)('A' + i / 26), call[2] = (char)('A' + i % 26), call[3] = 0;
        aprs_paths_put(&p, call, "X", 300);
    }
    CHECK(aprs_paths_get(&p, "N1ABC") != 0);
    aprs_paths_put(&p, "NEW", "Y", 400);
    CHECK(aprs_paths_get(&p, "N1ABC") == 0);
    CHECK_STR(aprs_paths_get(&p, "W1BAW")->path, "N1ABC-3*");
    CHECK_STR(aprs_paths_get(&p, "NEW")->path, "Y");
    CHECK_STR(aprs_paths_get(&p, "KAA")->path, "X");
    aprs_paths_put(&p, "LONGCALL-15", "WIDE1-1,WIDE2-1,WIDE3-1,WIDE4-1,WIDE5-1,WIDE6-1,WIDE7-1", 1);
    CHECK(aprs_paths_get(&p, "LONGCALL-15") == 0);           /* cut to fit: kept as "LONGCALL-" */
    CHECK_EQ(strlen(aprs_paths_get(&p, "LONGCALL-")->path), APRS_PATH - 1);
}

static void check_text(void)
{
    char t[8];

    aprs_age_text(0, t, sizeof t);
    CHECK_STR(t, "0s");
    aprs_age_text(59, t, sizeof t);
    CHECK_STR(t, "59s");
    aprs_age_text(60, t, sizeof t);
    CHECK_STR(t, "1m");
    aprs_age_text(3599, t, sizeof t);
    CHECK_STR(t, "59m");
    aprs_age_text(7200, t, sizeof t);
    CHECK_STR(t, "2h");
    aprs_age_text(86400 * 3 + 5, t, sizeof t);
    CHECK_STR(t, "3d");
    aprs_age_text(0xFFFFFFFFu, t, sizeof t);
    CHECK_STR(t, "49710d");
    aprs_age_text(59, t, 3);                                 /* cut */
    CHECK_STR(t, "5s");

    CHECK_STR(aprs_compass(0), "N");
    CHECK_STR(aprs_compass(22), "N");
    CHECK_STR(aprs_compass(23), "NE");
    CHECK_STR(aprs_compass(90), "E");
    CHECK_STR(aprs_compass(225), "SW");
    CHECK_STR(aprs_compass(337), "NW");
    CHECK_STR(aprs_compass(338), "N");
    CHECK_STR(aprs_compass(359), "N");
    CHECK_STR(aprs_compass(-90), "W");
}

static void check_scale(void)
{
    CHECK_EQ(aprs_scale_step(100, 0), 100);
    CHECK_EQ(aprs_scale_step(100, 1), 200);
    CHECK_EQ(aprs_scale_step(100, 2), 500);
    CHECK_EQ(aprs_scale_step(100, -1), 50);
    CHECK_EQ(aprs_scale_step(150, 0), 100);                  /* to a step first */
    CHECK_EQ(aprs_scale_step(5, -3), 5);                     /* the ends */
    CHECK_EQ(aprs_scale_step(1, 0), 5);
    CHECK_EQ(aprs_scale_step(50000, 1), 50000);
    CHECK_EQ(aprs_scale_step(0xFFFFFFFFu, 0), 50000);
    CHECK_EQ(aprs_scale_step(20000, 1), 50000);
}

static void check_order(void)
{
    uint32_t key[6] = { 30, 5, 30, 0, 99, 5 };
    uint16_t o[6];

    aprs_order(key, 6, o);
    CHECK_EQ(o[0], 3);
    CHECK_EQ(o[1], 1);
    CHECK_EQ(o[2], 5);
    CHECK_EQ(o[3], 0);
    CHECK_EQ(o[4], 2);
    CHECK_EQ(o[5], 4);
    aprs_order(key, 0, o);
}

int main(void)
{
    check_up();
    check_tnc2();
    check_paths();
    check_text();
    check_scale();
    check_order();
    return check_done("test_aprs_view");
}
