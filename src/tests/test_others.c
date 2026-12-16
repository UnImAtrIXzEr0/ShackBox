/* others.c: SET > Others' Information lines */
#include "host.h"
#include "lib.h"
#include "../app/others.c"

int main(void)
{
    char t[64];
    struct gps_state g;

    /* tags: "3060" is F0333036 (docs/ic705/DSP.md) */
    others_tag(0xF0333036u, 0xF0313132u, t);   /* the flash's "30601120" */
    CHECK_STR(t, "30601120");
    others_tag(0xF0333036u, 0, t);              /* a reply missing */
    CHECK_STR(t, "-");
    others_tag(0, 0xF0333036u, t);
    CHECK_STR(t, "-");
    others_tag(0x10000000u, 0x10000000u, t);    /* the filler, not a tag */
    CHECK_STR(t, "-");
    others_tag(0xFA333036u, 0xF0333036u, t);    /* the digit out of range */
    CHECK_STR(t, "-");
    others_tag(0xF0013036u, 0xF0333036u, t);    /* a character not printable */
    CHECK_STR(t, "-");

    /* uptime */
    others_uptime(t, sizeof t, 0);
    CHECK_STR(t, "0:00:00");
    others_uptime(t, sizeof t, 3723);
    CHECK_STR(t, "1:02:03");
    others_uptime(t, sizeof t, 86399);
    CHECK_STR(t, "23:59:59");
    others_uptime(t, sizeof t, 2 * 86400 + 3723);
    CHECK_STR(t, "2 d 01:02:03");
    others_uptime(t, 6, 3723);                  /* cut at the size */
    CHECK_STR(t, "1:02:");

    /* the GNSS receiver */
    memset(&g, 0, sizeof g);
    others_gps(t, sizeof t, &g);
    CHECK_STR(t, "off");
    g.on = 1;
    others_gps(t, sizeof t, &g);
    CHECK_STR(t, "on, not answering yet");
    g.answering = 1;
    g.in_view[0] = 7;
    g.in_view[3] = 4;
    others_gps(t, sizeof t, &g);
    CHECK_STR(t, "on, no fix yet, 11 satellites in view");
    g.fix = 1;
    g.fix_type = 3;
    g.sats = 9;
    others_gps(t, sizeof t, &g);
    CHECK_STR(t, "3D fix, 9 satellites used");
    g.fix_type = 2;
    others_gps(t, sizeof t, &g);
    CHECK_STR(t, "2D fix, 9 satellites used");

    return check_done("test_others");
}
