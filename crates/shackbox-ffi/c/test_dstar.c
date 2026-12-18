/* Host check of the D-STAR DR C interface: routes, a header made and read
 * back (bytes as in the Rust reference test), a reply route, and the
 * nearest repeaters of a small made-up list read line by line.
 *   make -C crates/shackbox-ffi/c test_dstar && ./test_dstar */
#include <stdio.h>
#include <string.h>
#include "shackbox_dstar.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
    char ur[9], r1[9], r2[9], my[9], sfx[5];
    CHECK(sizeof(struct sbx_dstar_rpt) == 56);
    CHECK(sbx_dstar_route(SBX_DSTAR_LOCAL, "N0RPT", 'B', NULL, 0, ur, r1, r2) == 1);
    CHECK(!strcmp(ur, "CQCQCQ  ") && !strcmp(r1, "N0RPT  B") && !strcmp(r2, "N0RPT  G"));
    CHECK(sbx_dstar_route(SBX_DSTAR_GATEWAY, "N0RPT", 'B', "KA1RPT", 'C', ur, r1, r2) == 1);
    CHECK(!strcmp(ur, "/KA1RPTC"));
    CHECK(sbx_dstar_route(SBX_DSTAR_CALLSIGN, "N0RPT", 'B', "n1abc", 0, ur, r1, r2) == 1);
    CHECK(!strcmp(ur, "N1ABC   "));
    CHECK(sbx_dstar_route(SBX_DSTAR_LINK, "N0RPT", 'B', "REF001", 'C', ur, r1, r2) == 1);
    CHECK(!strcmp(ur, "REF001CL"));
    CHECK(sbx_dstar_route(SBX_DSTAR_COMMAND, "N0RPT", 'B', NULL, 'U', ur, r1, r2) == 1);
    CHECK(!strcmp(ur, "       U"));
    CHECK(sbx_dstar_route(SBX_DSTAR_SIMPLEX, NULL, 0, NULL, 0, ur, r1, r2) == 1);
    CHECK(!strcmp(r1, "DIRECT  "));
    CHECK(sbx_dstar_route(SBX_DSTAR_LOCAL, "N0RPT", '1', NULL, 0, ur, r1, r2) == 0);
    CHECK(sbx_dstar_route(9, "N0RPT", 'B', NULL, 0, ur, r1, r2) == 0);

    uint8_t h[41];
    CHECK(sbx_dstar_header("N0CALL", "705", "CQCQCQ", "N0RPT  B", "N0RPT  G", h) == 1);
    CHECK(h[0] == 0x40 && h[39] == 0x03 && h[40] == 0x06);   /* the reference bytes */
    CHECK(sbx_dstar_parse(h, ur, r1, r2, my, sfx) == 1);
    CHECK(!strcmp(my, "N0CALL  ") && !strcmp(sfx, "705 ") && !strcmp(r1, "N0RPT  B"));
    CHECK(sbx_dstar_reply(h, ur, r1, r2) == 1);
    CHECK(!strcmp(ur, "N0CALL  ") && !strcmp(r1, "N0RPT  B") && !strcmp(r2, "N0RPT  G"));
    h[20] ^= 1;
    CHECK(sbx_dstar_parse(h, ur, r1, r2, my, sfx) == 0);

    const char *list[] = {
        "# made up",
        "Name,Call,Module,Frequency,Offset,Latitude,Longitude",
        "Far,N1RPT,A,1293.0,-20.0,41.8240,-71.4128",
        "Near,N0RPT,B,145.150,-0.600,42.3601,-71.0589",
        "Mid,KA1RPT,C,442.1,+5.0,42.0,-71.0",
        "bad,N2RPT,B,x,-0.6,1,1",
    };
    sbx_dstar_list_begin(423500000, -710500000, 0);
    int reps = 0;
    for (unsigned i = 0; i < sizeof list / sizeof list[0]; i++)
        reps += sbx_dstar_list_line(list[i], (int)strlen(list[i]));
    uint32_t lines, bad;
    sbx_dstar_list_stats(&lines, &bad);
    CHECK(reps == 3 && lines == 5 && bad == 1);
    CHECK(sbx_dstar_near_count() == 3);
    struct sbx_dstar_rpt r;
    for (int i = 0; sbx_dstar_near_get(i, &r); i++)
        printf("%d: %-8s %s %u Hz %+d Hz, %u m\n", i, r.name, r.rpt1, (unsigned)r.freq_hz, (int)r.offset_hz,
               (unsigned)r.dist_m);
    CHECK(sbx_dstar_near_get(0, &r) == 1 && !strcmp(r.name, "Near") && r.freq_hz == 145150000u && r.dist_m < 2000);
    CHECK(!strcmp(r.gateway, "N0RPT  G"));
    CHECK(sbx_dstar_near_get(2, &r) == 1 && !strcmp(r.name, "Far"));
    CHECK(sbx_dstar_near_get(3, &r) == 0);
    printf(fails ? "test_dstar: %d FAILED\n" : "test_dstar: ok\n", fails);
    return fails != 0;
}
