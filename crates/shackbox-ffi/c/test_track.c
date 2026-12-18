/* Host test of the GPS track logger C interface. */
#include "shackbox_track.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void) {
    uint8_t b[512];
    sbx_track_init(-1, -1, -1, -1);
    int n = sbx_track_begin(0, NULL, b, sizeof b);
    CHECK(n > 0 && !memcmp(b, "time_utc,", 9));
    n = sbx_track_offer(1797533683u, 423601234, -710589000, 1, 123, 2500, 9050, 0, b, sizeof b);
    CHECK(n > 0);
    b[n > 0 ? n : 0] = 0;
    CHECK(!strcmp((char *)b, "2026-12-17T18:54:43Z,42.3601234,-71.0589000,12.3,90.0,90.50\n"));
    /* 10 m later: not kept. 30 m later: kept. */
    CHECK(sbx_track_offer(1797533684u, 423602134, -710589000, 0, 0, 1000, 9050, 0, b, sizeof b) == 0);
    CHECK(sbx_track_offer(1797533686u, 423603934, -710589000, 0, 0, 1000, 9050, 0, b, sizeof b) > 0);
    /* Too small a buffer. */
    CHECK(sbx_track_offer(1797533690u, 423613934, -710589000, 0, 0, 1000, 9050, 0, b, 5) == -1);
    uint32_t off = 0, kept = 0;
    sbx_track_counts(&off, &kept);
    CHECK(off == 4 && kept == 3);

    sbx_track_init(100, 60, -1, -1);
    n = sbx_track_begin(1, "Trip", b, sizeof b);
    CHECK(n > 0 && strstr((char *)b, "<name>Trip</name>") != NULL);
    n = sbx_track_offer(1000, 0, 0, 0, 0, 0, -1, 1, b, sizeof b);
    CHECK(n > 0 && !memcmp(b, "<trkpt lat=\"0.0000000\"", 22));
    CHECK(sbx_track_offer(1030, 100, 0, 0, 0, 0, -1, 1, b, sizeof b) == 0);   /* 1 m, 30 s */
    CHECK(sbx_track_offer(1060, 100, 0, 0, 0, 0, -1, 1, b, sizeof b) > 0);    /* heartbeat */
    n = sbx_track_end(1, b, sizeof b);
    CHECK(n > 0 && !memcmp(b, "</trkseg>", 9));
    CHECK(sbx_track_end(0, b, sizeof b) == 0);

    if (fails) { printf("test_track: %d failed\n", fails); return 1; }
    printf("test_track: ok\n");
    return 0;
}
