/* dmm_stat.c: min/max/mean, the trend, the alarm's limits, the dial's
 * step, the log's names and rows */
#include "host.h"
#include "../app/dmm_stat.c"
#include "../app/dmm_line.c"
#include "../app/home_cfg.c"

/* x V (to a thousandth) in nano-volts */
#define V(x) ((int64_t)((x) * 1000 + ((x) < 0 ? -0.5 : 0.5)) * 1000000)

static void test_stats(void)
{
    struct dmm_stats s;

    dmm_stats_reset(&s);
    CHECK_EQ(s.n, 0);
    dmm_stats_put(&s, DMM_FAM_V, V(12));
    dmm_stats_put(&s, DMM_FAM_V, V(11.5));
    dmm_stats_put(&s, DMM_FAM_V, V(13));
    CHECK_EQ(s.n, 3);
    CHECK_EQ(s.min, V(11.5));
    CHECK_EQ(s.max, V(13));
    CHECK_EQ(s.mean, V(12.166) + 666666);       /* 36.5 / 3 */
    CHECK_EQ(s.mean * 3 + s.rem, V(36.5));     /* the remainder kept */
    /* negative values; the mean exact over many, no drift */
    dmm_stats_reset(&s);
    for (int i = 0; i < 1000; i++)
        dmm_stats_put(&s, DMM_FAM_A, i % 2 ? -7 : 10);
    CHECK_EQ(s.min, -7);
    CHECK_EQ(s.max, 10);
    CHECK(s.mean == 1 || s.mean == 2);  /* 1.5 */
    CHECK_EQ(s.mean * 1000 + s.rem, 1500);     /* the sum, exactly */
    CHECK_EQ(s.n, 1000);
    /* another family: from the start */
    dmm_stats_put(&s, DMM_FAM_OHM, 4700LL * DMM_NANO);
    CHECK_EQ(s.n, 1);
    CHECK_EQ(s.fam, DMM_FAM_OHM);
    CHECK_EQ(s.min, 4700LL * DMM_NANO);
    /* huge values: clamped, no overflow */
    dmm_stats_put(&s, DMM_FAM_OHM, INT64_MAX - 5);
    dmm_stats_put(&s, DMM_FAM_OHM, -INT64_MAX);
    CHECK_EQ(s.max, CLAMP);
    CHECK_EQ(s.min, -CLAMP);
}

static void test_trend(void)
{
    static struct dmm_trend t;
    int64_t out[DMM_TREND_N], lo = 0, hi = 0;

    dmm_trend_reset(&t);
    CHECK_EQ(dmm_trend_get(&t, out, DMM_TREND_N), 0);
    CHECK_EQ(dmm_trend_range(out, 0, &lo, &hi), 0);
    dmm_trend_put(&t, DMM_FAM_V, V(1));
    dmm_trend_put(&t, DMM_FAM_V, DMM_GAP);
    dmm_trend_put(&t, DMM_FAM_V, V(3));
    CHECK_EQ(dmm_trend_get(&t, out, DMM_TREND_N), 3);
    CHECK_EQ(out[0], V(1));
    CHECK_EQ(out[1], DMM_GAP);
    CHECK_EQ(out[2], V(3));
    CHECK_EQ(dmm_trend_range(out, 3, &lo, &hi), 1);
    CHECK_EQ(lo, V(1));
    CHECK_EQ(hi, V(3));
    /* full: the oldest go */
    for (int i = 0; i < DMM_TREND_N + 10; i++)
        dmm_trend_put(&t, DMM_FAM_V, i);
    CHECK_EQ(dmm_trend_get(&t, out, DMM_TREND_N), DMM_TREND_N);
    CHECK_EQ(out[0], 10);
    CHECK_EQ(out[DMM_TREND_N - 1], DMM_TREND_N + 9);
    CHECK_EQ(dmm_trend_get(&t, out, 5), 5);     /* the newest five */
    CHECK_EQ(out[4], DMM_TREND_N + 9);
    /* another family: from the start; a gap keeps it */
    dmm_trend_put(&t, DMM_FAM_OHM, 5);
    dmm_trend_put(&t, DMM_FAM_A, DMM_GAP);
    CHECK_EQ(dmm_trend_get(&t, out, DMM_TREND_N), 2);
    CHECK_EQ(t.fam, DMM_FAM_OHM);
    CHECK_EQ(dmm_trend_range(out + 1, 1, &lo, &hi), 0);
}

static void test_alarm(void)
{
    struct dmm_alarm a;

    memset(&a, 0, sizeof a);
    a.fam = DMM_FAM_V;
    a.have_hi = a.have_lo = 1;
    a.hi = V(13.8);
    a.lo = V(11.5);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(20), 0), 0);     /* off */
    a.on = 1;
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(12.6), 0), 0);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(13.9), 0), DMM_AL_HIGH);
    CHECK_EQ(a.state, DMM_AL_HIGH);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(14), 0), 0);      /* still out: said once */
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(13.78), 0), 0);   /* inside, but not by 0.5 % */
    CHECK_EQ(a.state, DMM_AL_HIGH);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(13.7), 0), 0);    /* back in */
    CHECK_EQ(a.state, DMM_AL_IN);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(13.81), 0), DMM_AL_HIGH);    /* out again: said again */
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(11.4), 0), DMM_AL_LOW);      /* straight across */
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(11.52), 0), 0);
    CHECK_EQ(a.state, DMM_AL_LOW);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(11.6), 0), 0);
    CHECK_EQ(a.state, DMM_AL_IN);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, 0, 1), DMM_AL_HIGH);          /* OL: over */
    /* another quantity: quiet */
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_OHM, V(1), 0), 0);
    CHECK_EQ(a.state, DMM_AL_IN);
    /* the low limit alone; OL is not under it */
    a.have_hi = 0;
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, 0, 1), 0);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, V(100), 0), 0);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, -V(100), 0), DMM_AL_LOW);
    /* none set: quiet */
    a.have_lo = 0;
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, -V(100), 0), 0);
    /* negative limits: the margin from their size */
    a.have_lo = 1;
    a.lo = -V(10);
    a.state = DMM_AL_IN;
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, -V(10.1), 0), DMM_AL_LOW);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, -V(9.97), 0), 0);
    CHECK_EQ(a.state, DMM_AL_LOW);
    CHECK_EQ(dmm_alarm_check(&a, DMM_FAM_V, -V(9.9), 0), 0);
    CHECK_EQ(a.state, DMM_AL_IN);
}

static void test_step(void)
{
    CHECK_EQ(dmm_step(0), 1000000);                 /* 1 mV near zero */
    CHECK_EQ(dmm_step(V(0.05)), 1000000);
    CHECK_EQ(dmm_step(V(12.6)), 100000000);         /* 0.1 V */
    CHECK_EQ(dmm_step(-V(12.6)), 100000000);
    CHECK_EQ(dmm_step(V(0.5)), 1000000);            /* 1 mV at 500 mV */
    CHECK_EQ(dmm_step(4700LL * DMM_NANO), 10LL * DMM_NANO);   /* 10 ohm at 4.7 kohm */
    CHECK(dmm_step(INT64_MAX) > 0);
}

static void test_csv(void)
{
    struct dmm_reading r;
    char t[128];

    dmm_csv_name(t, 2026, 12, 16);
    CHECK_STR(t, "20261216.CSV");
    dmm_csv_name(t, 0, 0, 0);
    CHECK_STR(t, "NOTIME.CSV");
    CHECK_EQ(dmm_parse("DMM1 seq=1 ok=1 meter=OW18E fn=VDC val=12.345 unit=V flags=AUTO,HOLD\n", 69, &r), 0);
    CHECK_EQ(dmm_csv_row(t, sizeof t, "2026-12-16T12:34:56Z", 812, &r), 55);
    CHECK_STR(t, "2026-12-16T12:34:56Z,812,12.345,V,VDC,AUTO;HOLD,OW18E\r\n");
    CHECK_EQ(dmm_parse("DMM1 seq=1 ok=1 fn=OHM val=OL unit=Mohm flags=-\n", 48, &r), 0);
    CHECK(dmm_csv_row(t, sizeof t, "", 5, &r) > 0);
    CHECK_STR(t, ",5,OL,Mohm,OHM,,\r\n");
    CHECK_EQ(dmm_csv_row(t, 10, "", 5, &r), 0);     /* did not fit */
    CHECK_EQ(strlen(DMM_CSV_HEAD), 40);
}

int main(void)
{
    test_stats();
    test_trend();
    test_alarm();
    test_step();
    test_csv();
    return check_done("test_dmm_stat");
}
