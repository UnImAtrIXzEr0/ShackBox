/* Host test of the APRS frequency C interface. */
#include "shackbox_aprsfreq.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int run(const char *dst, const char *info, struct sbx_aprs_freq *o) {
    memset(o, 0x55, sizeof *o);
    return sbx_aprs_freq(dst, (const uint8_t *)info, (int)strlen(info), o);
}

int main(void) {
    struct sbx_aprs_freq f;
    CHECK(sizeof f == 68);
    CHECK(offsetof(struct sbx_aprs_freq, name) == 48);
    CHECK(offsetof(struct sbx_aprs_freq, dstar_rpt) == 58);

    CHECK(run("APRS", "!4903.50N/07201.75W>146.520MHz T100 R10m Enroute", &f) == SBX_AFREQ_COMMENT);
    CHECK(f.khz == 146520 && f.tone_kind == 1 && f.tone == 1000 && f.range == 10 && !f.range_km && !f.offset_known);

    CHECK(run("APRS", ";146.94-ab*111111z4903.50N/07201.75WrT079 -060 R25m", &f) == SBX_AFREQ_OBJECT);
    CHECK(f.khz == 146940 && f.tone == 797 && f.offset_known && f.offset_khz == -600 && !strcmp(f.name, "146.94-ab"));

    CHECK(run(NULL, ":N0CALL-7  :QSY 146.550MHz?", &f) == SBX_AFREQ_QSY);
    CHECK(f.khz == 146550 && f.qsy_mode == 2 && !strcmp(f.name, "N0CALL-7"));

    CHECK(run(NULL, ">145.670MHz D-STAR>W1ABC  B", &f) == SBX_AFREQ_STATUS);
    CHECK(f.dstar && !strcmp(f.dstar_rpt, "W1ABC  B"));

    CHECK(run("APRS", "!4903.50N/07201.75W>no frequency here", &f) == 0);
    CHECK(sbx_aprs_freq("APRS", NULL, 5, &f) == 0);
    CHECK(sbx_aprs_freq("APRS", (const uint8_t *)"!", 1, NULL) == 0);

    if (fails) { printf("test_aprsfreq: %d failed\n", fails); return 1; }
    printf("test_aprsfreq: ok\n");
    return 0;
}
