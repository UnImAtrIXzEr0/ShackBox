/* sat_list.c (TLE.TXT and SATS.TXT) and sat_tune.c (TRACK's tuning) */
#include <stdio.h>
#include <string.h>
#include "host.h"
#include "../app/sat_math.c"
#include "../app/sat_sgp4.c"
#include "../app/sat_list.c"
#include "../app/sat_tune.c"

static const char TLE[] =
    "ISS (ZARYA)\r\n"
    "1 25544U 98067A   08264.51782528 -.00002182  00000-0 -11606-4 0  2927\r\n"
    "2 25544  51.6416 247.4627 0006703 130.5360 325.0288 15.72125391563537\r\n"
    "\r\n"
    "BADSUM\n"
    "1 25544U 98067A   08264.51782528 -.00002182  00000-0 -11606-4 0  2928\n"
    "2 25544  51.6416 247.4627 0006703 130.5360 325.0288 15.72125391563537\n"
    /* the two-line form, no name: the verification set's 00005 */
    "1 00005U 58002B   00179.78495062  .00000023  00000-0  28098-4 0  4753\n"
    "2 00005  34.2682 348.7242 1859667 331.7664  19.3264 10.82419157413667\n";

static void lines(void)
{
    uint32_t cat, hz;
    int mode;
    char name[SAT_NAME];

    CHECK_EQ(sat_list_line("25544 145.800 FM ISS voice", 26, &cat, &hz, &mode, name), 1);
    CHECK_EQ(cat, 25544);
    CHECK_EQ(hz, 145800000);
    CHECK_EQ(mode, SAT_MODE_FM);
    CHECK_STR(name, "ISS voice");
    CHECK_EQ(sat_list_line("  44909\t435.640  usb\r", 22, &cat, &hz, &mode, name), 1);
    CHECK_EQ(hz, 435640000);
    CHECK_EQ(mode, SAT_MODE_USB);
    CHECK_STR(name, "");
    CHECK_EQ(sat_list_line("7530 145.9505 CW", 16, &cat, &hz, &mode, name), 1);
    CHECK_EQ(hz, 145950500);
    CHECK_EQ(mode, SAT_MODE_CW);
    CHECK_EQ(sat_list_line("1 436.795123 FM A very long satellite name", 42, &cat, &hz, &mode, name), 1);
    CHECK_EQ(hz, 436795123);
    CHECK_EQ((int)strlen(name), SAT_NAME - 1);
    CHECK_EQ(sat_list_line("# a comment", 11, &cat, &hz, &mode, name), 0);
    CHECK_EQ(sat_list_line("   ", 3, &cat, &hz, &mode, name), 0);
    CHECK_EQ(sat_list_line("25544 145.800 DV ISS", 20, &cat, &hz, &mode, name), -1);
    CHECK_EQ(sat_list_line("25544 145.8.0 FM", 16, &cat, &hz, &mode, name), -1);
    CHECK_EQ(sat_list_line("ISS 145.800 FM", 14, &cat, &hz, &mode, name), -1);
    CHECK_EQ(sat_list_line("25544", 5, &cat, &hz, &mode, name), -1);
    CHECK_EQ(sat_list_line("25544 0 FM", 10, &cat, &hz, &mode, name), -1);
    CHECK_STR(sat_list_mode_name(SAT_MODE_LSB), "LSB");
    CHECK_STR(sat_list_mode_name(99), "");
}

static struct sat_set set;

static void build(void)
{
    static const char sats[] =
        "# NORAD MHz mode name\n"
        "5 145.000 USB\n"
        "25544 145.800 FM\n"
        "99999 435.000 FM GONE\n"
        "what\n";

    /* no SATS.TXT: every good set, the name lines' names */
    CHECK_EQ(sat_list_build(&set, TLE, (int)strlen(TLE), 0, 0), 2);
    CHECK_EQ(set.tle_sets, 2);
    CHECK_EQ(set.tle_bad, 1);
    CHECK_STR(set.e[0].name, "ISS (ZARYA)");
    CHECK_EQ(set.e[0].down_hz, 0);
    CHECK_STR(set.e[1].name, "5");
    CHECK_EQ(set.e[1].tle.catalog, 5);

    /* SATS.TXT: its order, its downlinks; the missing and the bad counted */
    CHECK_EQ(sat_list_build(&set, TLE, (int)strlen(TLE), sats, (int)strlen(sats)), 2);
    CHECK_EQ(set.e[0].tle.catalog, 5);
    CHECK_EQ(set.e[0].mode, SAT_MODE_USB);
    CHECK_EQ(set.e[1].tle.catalog, 25544);
    CHECK_EQ(set.e[1].down_hz, 145800000);
    CHECK_STR(set.e[1].name, "ISS (ZARYA)");
    CHECK_EQ(set.sats_lines, 3);
    CHECK_EQ(set.sats_bad, 1);
    CHECK_EQ(set.missing, 1);
    CHECK_EQ(set.first_missing, 99999);
    CHECK_EQ(set.more, 0);

    /* one satellite, two downlinks: both rows, one element set */
    {
        static const char two[] = "25544 437.800 FM ISS rptr\n25544 145.800 FM ISS voice\n";

        CHECK_EQ(sat_list_build(&set, TLE, (int)strlen(TLE), two, (int)strlen(two)), 2);
        CHECK_STR(set.e[0].name, "ISS rptr");
        CHECK_EQ(set.e[0].down_hz, 437800000);
        CHECK_STR(set.e[1].name, "ISS voice");
        CHECK_EQ(set.e[1].tle.catalog, 25544);
        CHECK_EQ(set.missing, 0);
    }
    /* empty files */
    CHECK_EQ(sat_list_build(&set, "", 0, "", 0), 0);
    CHECK_EQ(set.tle_sets, 0);
    /* a line 2 with no line 1 before it, and a name with no lines */
    CHECK_EQ(sat_list_build(&set, TLE + 13 + 71, (int)strlen(TLE) - 13 - 71, 0, 0), 1);
}

static void many(void)
{
    static char tle[40 * 142 + 1], sats[40 * 24];
    int at = 0, st = 0;

    for (int i = 0; i < 40; i++) {
        char l1[80], l2[80];

        snprintf(l1, sizeof l1, "1 %05dU 98067A   08264.51782528 -.00002182  00000-0 -11606-4 0  292", 100 + i);
        snprintf(l2, sizeof l2, "2 %05d  51.6416 247.4627 0006703 130.5360 325.0288 15.7212539156353", 100 + i);
        at += snprintf(tle + at, sizeof tle - at, "%s%d\n%s%d\n", l1, sat_tle_checksum(l1, 68), l2,
                       sat_tle_checksum(l2, 68));
        st += snprintf(sats + st, sizeof sats - st, "%d 145.%03d FM\n", 100 + i, i);
    }
    CHECK_EQ(sat_list_build(&set, tle, at, 0, 0), SAT_MAX);
    CHECK_EQ(set.more, 1);
    CHECK_EQ(sat_list_build(&set, tle, at, sats, st), SAT_MAX);
    CHECK_EQ(set.more, 1);
    CHECK_EQ(set.e[SAT_MAX - 1].down_hz, 145000000u + (SAT_MAX - 1) * 1000u);
}

static void tune(void)
{
    struct sat_tune t;
    uint32_t radio = 145790000;

    /* the first step: tuned */
    sat_tune_start(&t);
    CHECK_EQ(sat_tune_step(&t, 145803404, radio, 0), 145803404);
    /* the radio not there yet (it reports the old one): nothing again */
    CHECK_EQ(sat_tune_step(&t, 145803400, radio, 0), 0);
    radio = 145803404;
    CHECK_EQ(sat_tune_step(&t, 145803398, radio, 0), 0);      /* 6 Hz: under the SSB step */
    CHECK_EQ(sat_tune_step(&t, 145803390, radio, 0), 145803390);
    radio = 145803390;
    /* the operator turns the dial 500 Hz up: kept, and followed */
    radio += 500;
    CHECK_EQ(sat_tune_step(&t, 145803380, radio, 0), 145803880);
    CHECK_EQ(t.offset, 500);
    radio = 145803880;
    CHECK_EQ(sat_tune_step(&t, 145803370, radio, 0), 145803870);
    radio = 145803870;
    /* the radio rounding ours by a hertz is not the operator */
    radio = 145803871;
    CHECK_EQ(sat_tune_step(&t, 145803370, radio, 0), 0);
    CHECK_EQ(t.offset, 500);

    /* FM: on the 100 Hz, and 100 Hz steps */
    sat_tune_start(&t);
    CHECK_EQ(sat_tune_step(&t, 436805433, 436795000, 1), 436805400);
    radio = 436805400;
    CHECK_EQ(sat_tune_step(&t, 436805390, radio, 1), 0);
    CHECK_EQ(sat_tune_step(&t, 436805360, radio, 1), 0);      /* rounds to 436805400: there */
    CHECK_EQ(sat_tune_step(&t, 436805330, radio, 1), 436805300);  /* one step off */
    radio = 436805300;
    CHECK_EQ(sat_tune_step(&t, 436805240, radio, 1), 436805200);
    /* nothing known of the radio: from our last */
    sat_tune_start(&t);
    CHECK_EQ(sat_tune_step(&t, 145800000, 0, 0), 145800000);
    CHECK_EQ(sat_tune_step(&t, 145800005, 0, 0), 0);
    CHECK_EQ(sat_tune_step(&t, -5, 0, 0), 0);
}

int main(void)
{
    lines();
    build();
    many();
    tune();
    return check_done("test_sat_list");
}
