/* Host check of the satellite C interface the way the ShackBox firmware
 * would call it: load a card file's text, set the GPS position, list the
 * next day's passes, follow one with Doppler for a 435 MHz downlink, and
 * draw its sky track.
 *   make -C crates/shackbox-ffi/c test_sat && ./test_sat */
#include <stdio.h>
#include <string.h>
#include "shackbox_sat.h"

static const char card[] =
    "# satellites for the card\r\n"
    "ISS (ZARYA)\r\n"
    "1 25544U 98067A   08264.51782528 -.00002182  00000-0 -11606-4 0  2927\r\n"
    "2 25544  51.6416 247.4627 0006703 130.5360 325.0288 15.72125391563537\r\n"
    "BROKEN\r\n"
    "1 25544U 98067A   08264.51782528 -.00002182  00000-0 -11606-4 0  2920\r\n"
    "2 25544  51.6416 247.4627 0006703 130.5360 325.0288 15.72125391563537\r\n";

#define CHECK(c, n) do { if (!(c)) { printf("FAIL %d: %s\n", n, #c); return n; } } while (0)

int main(void)
{
    CHECK(sbx_sat_load(card, (uint32_t)strlen(card)) == 1, 1);
    uint32_t broken = 0, no_room = 9;
    sbx_sat_load_stats(&broken, &no_room);
    CHECK(broken == 1 && no_room == 0, 2);
    struct sbx_sat_load_error le;
    CHECK(sbx_sat_load_error(0, &le) == 0, 3);
    CHECK(le.code == SBX_SAT_TLE_CHECKSUM && le.line == 6, 4);

    int idx = sbx_sat_find(25544);
    CHECK(idx == 0, 5);
    struct sbx_sat_info info;
    CHECK(sbx_sat_info(0, &info) == 0, 6);
    CHECK(strcmp(info.name, "ISS (ZARYA)") == 0 && info.status == 0, 7);
    /* 2008-09-20 12:25:40.104 UTC */
    CHECK(info.epoch_ms == 1221913540104LL, 8);

    struct sbx_sat_look lk;
    CHECK(sbx_sat_look(0, info.epoch_ms, &lk) == SBX_SAT_E_NO_OBSERVER, 9);
    CHECK(sbx_sat_set_observer(42360000, -71060000, 20) == 0, 10);
    CHECK(sbx_sat_look(0, info.epoch_ms, &lk) == 0, 11);
    CHECK(lk.alt_m > 300000 && lk.alt_m < 400000, 12);   /* ISS in 2008 */

    struct sbx_sat_pass p[16];
    int stopped = -99;
    int n = sbx_sat_passes(0, info.epoch_ms, 86400, 1000, p, 16, &stopped);
    CHECK(n >= 2 && stopped == 0, 13);
    for (int i = 0; i < n; i++) {
        CHECK(p[i].aos_ms < p[i].tca_ms && p[i].tca_ms < p[i].los_ms, 14);
        CHECK(p[i].max_el_cdeg >= 1000, 15);
        if (i) CHECK(p[i].aos_ms > p[i - 1].los_ms, 16);
        printf("pass %d: AOS +%lld s az %u, max %d.%02d deg, LOS +%lld s az %u\n", i,
               (long long)(p[i].aos_ms - info.epoch_ms) / 1000, p[i].aos_az_cdeg / 100,
               p[i].max_el_cdeg / 100, p[i].max_el_cdeg % 100,
               (long long)(p[i].los_ms - info.epoch_ms) / 1000, p[i].los_az_cdeg / 100);
    }

    /* Doppler through the highest pass: falls steadily, 435.000 MHz +- < 12 kHz. */
    int best = 0;
    for (int i = 1; i < n; i++) if (p[i].max_el_cdeg > p[best].max_el_cdeg) best = i;
    uint32_t prev = 0xffffffffu, f;
    for (int64_t t = p[best].aos_ms; t <= p[best].los_ms; t += 10000) {
        CHECK(sbx_sat_rx_freq(0, t, 435000000u, &f) == 0, 17);
        CHECK(f <= prev, 18);
        CHECK(f > 435000000u - 12000u && f < 435000000u + 12000u, 19);
        prev = f;
    }
    CHECK(sbx_sat_rx_freq(0, p[best].aos_ms, 435000000u, &f) == 0 && f > 435000000u, 20);
    CHECK(sbx_sat_rx_freq(0, p[best].los_ms, 435000000u, &f) == 0 && f < 435000000u, 21);

    /* Sky track: starts and ends on the 10-degree ring (radius 100 * 80/90),
     * stays inside the circle. */
    struct sbx_sat_point pts[128];
    int k = sbx_sat_track(0, p[best].aos_ms, p[best].los_ms, 15, pts, 128);
    CHECK(k > 10 && k < 128, 22);
    for (int i = 0; i < k; i++) {
        int16_t x, y;
        sbx_sat_sky_xy(pts[i].az_cdeg, pts[i].el_cdeg, 100, &x, &y);
        long r2 = (long)x * x + (long)y * y;
        CHECK(r2 <= 101L * 101L, 23);
        if (i == 0 || i == k - 1) CHECK(r2 >= 88L * 88L && r2 <= 90L * 90L, 24);
    }

    CHECK(sbx_sat_info(1, &info) == SBX_SAT_E_INDEX, 25);
    CHECK(sbx_sat_passes(0, 0, 0, 0, p, 16, NULL) == SBX_SAT_E_ARG, 26);
    printf("test_sat: ok (%d passes)\n", n);
    return 0;
}
