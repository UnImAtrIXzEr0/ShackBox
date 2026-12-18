/* Host test of the HamClock web page feed C interface. */
#include "shackbox_hamclock.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void) {
    static char b[4096];
    sbx_hamclock_clear();
    sbx_hamclock_solar_clear();
    CHECK(sbx_hamclock_spot("K1ABC", SBX_HC_FT8, SBX_HC_AT_GRID, "FN42", 0, 0, NULL, 14075, -12, 970) == 0);
    CHECK(sbx_hamclock_spot("N0CALL-9", SBX_HC_APRS, SBX_HC_AT_POS, NULL, 41250000, -72750000, NULL, 144390, SBX_HC_NO_SNR, 990) == 0);
    CHECK(sbx_hamclock_spot("K1ABC", SBX_HC_DV, SBX_HC_AT_PREFIX, NULL, 39000000, -98000000, "DMR", 0, SBX_HC_NO_SNR, 950) == 0);
    CHECK(sbx_hamclock_spot("K1ABC", 0, SBX_HC_AT_GRID, "FN42", 0, 0, NULL, 0, 0, 1) == -1);
    CHECK(sbx_hamclock_spot("K1ABC", SBX_HC_FT8, SBX_HC_AT_GRID, "ZZ99", 0, 0, NULL, 0, 0, 1) == -1);
    CHECK(sbx_hamclock_count() == 3);

    static const char kp[] = "[{\"time_tag\":\"2026-12-17T21:00:00\",\"Kp\":1.67,\"a_running\":6,\"station_count\":8}]";
    CHECK(sbx_hamclock_solar_file(SBX_HC_KP_JSON, (const uint8_t *)kp, sizeof kp - 1) == 0);
    static const char dsi[] = ":Product: x\n#\n2026 12 17   92     37       60      0    -999      *   0  0  0  0  0  0  0\n";
    CHECK(sbx_hamclock_solar_file(SBX_HC_DAILY_SOLAR, (const uint8_t *)dsi, sizeof dsi - 1) == 0);
    CHECK(sbx_hamclock_solar_file(SBX_HC_DAILY_GEOMAG, (const uint8_t *)dsi, sizeof dsi - 1) == -1);
    CHECK(sbx_hamclock_solar_file(SBX_HC_KP_JSON, NULL, 0) == -1);

    struct sbx_hamclock_solar s;
    CHECK(sbx_hamclock_solar_get(&s) == 0);
    CHECK(s.kp_x100 == 167 && s.kp_t == 1797541200u);
    CHECK(s.sfi_x10 == 920 && s.ssn == 37 && s.a == -1 && s.xray[0] == 0);

    int n = sbx_hamclock_json(1000, 1797600000u, 1, 41500000, -73000000, NULL, 14074000, "USB", b, sizeof b - 1);
    CHECK(n > 0);
    b[n > 0 ? n : 0] = 0;
    static const char head[] = "{\"v\":1,\"now\":1000,\"utc\":1797600000,\"own\":{\"lat\":41.500000,\"lon\":-73.000000,\"grid\":\"FN31mm\"},\"radio\":{\"hz\":14074000,\"band\":\"20m\",\"mode\":\"USB\"},\"solar\":{\"sfi\":92.0,";
    CHECK(!strncmp(b, head, sizeof head - 1));
    CHECK(strstr(b, "\"stations\":[{\"call\":\"N0CALL-9\"") != NULL);
    CHECK(n > 2 && b[n - 2] == ']' && b[n - 1] == '}');
    /* Smaller: still whole. Too small: 0. NULL: -1. */
    int m = sbx_hamclock_json(1000, 1797600000u, 1, 41500000, -73000000, NULL, 14074000, "USB", b, (uint32_t)n - 1);
    CHECK(m > 0 && m < n && b[m - 1] == '}');
    CHECK(sbx_hamclock_json(1000, 0, 0, 0, 0, NULL, 0, NULL, b, 8) == 0);
    CHECK(sbx_hamclock_json(1000, 0, 0, 0, 0, NULL, 0, NULL, NULL, 8) == -1);

    sbx_hamclock_expire(1000, 20);
    CHECK(sbx_hamclock_count() == 1);
    sbx_hamclock_clear();
    CHECK(sbx_hamclock_count() == 0);

    if (fails) { printf("test_hamclock: %d failed\n", fails); return 1; }
    printf("test_hamclock: ok\n");
    return 0;
}
