/* Host test of the repeater directory C interface. */
#include "shackbox_rptdir.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void line(const char *s) { sbx_rptdir_line(s, (int)strlen(s)); }

int main(void) {
    CHECK(sizeof(struct sbx_rpt) == 72);
    CHECK(offsetof(struct sbx_rpt, call) == 36);
    CHECK(offsetof(struct sbx_rpt, name) == 47);

    CHECK(sbx_rptdir_begin(950000000, 0, 0, 0, 0, -1, 0) == -1);
    /* Boston, 2 m and 70 cm, FM only, 100 km. */
    CHECK(sbx_rptdir_begin(423601000, -710589000, 100, SBX_RPT_BAND_2M | SBX_RPT_BAND_70CM,
                           1u << SBX_RPT_FM, -1, 0) == 0);
    line("# test list");
    line("Frequency,Offset,Tone,Mode,Call,Name,Lat,Lon\r");
    line("146.940,-0.600,100.0,FM,TEST1,Near,42.40,-71.00");
    line("442.500,+5.000,88.5,FM,TEST3,Also near,42.30,-71.10");
    line("145.670,-0.600,,DSTAR,TEST4,DV one,42.35,-71.05");
    line("147.000,+0.600,,FM,TEST2,Far,40.7128,-74.0060");
    line("not,a,repeater");
    CHECK(sbx_rptdir_count() == 2);
    struct sbx_rpt r;
    CHECK(sbx_rptdir_get(0, &r) == 0);
    CHECK(r.out_khz == 146940 && r.offset_khz == -600 && r.tone_dhz == 1000 && !strcmp(r.call, "TEST1"));
    CHECK(r.dist_m > 5000 && r.dist_m < 7500);
    CHECK(sbx_rptdir_get(1, &r) == 0 && !strcmp(r.name, "Also near") && r.offset_khz == 5000);
    CHECK(sbx_rptdir_get(2, &r) == -1);
    int lines = 0, errors = 0;
    sbx_rptdir_stats(&lines, &errors);
    CHECK(lines == 7 && errors == 1);

    if (fails) { printf("test_rptdir: %d failed\n", fails); return 1; }
    printf("test_rptdir: ok\n");
    return 0;
}
