/* rpt.c: RPT.CSV's lines taken or skipped, and the NEAR order. Made-up
 * repeaters only: placeholder calls, round frequencies and positions. */
#include "host.h"
#include "lib.h"
#include "../app/dv_cs.c"
#include "../app/rpt.c"

static struct rpt list[RPT_N];
static char big[RPT_FILE_MAX];

static int line(const char *s, struct rpt *r)
{
    return rpt_line(s, (int)strlen(s), r);
}

static void test_good(void)
{
    struct rpt r;

    CHECK_EQ(line("Example DV,N0CALL B,N0CALL G,145.500000,-,0.600000,DV,Club,45.000000,-75.000000", &r), 1);
    CHECK_STR(r.name, "Example DV");
    CHECK_STR(r.call, "N0CALL B");
    CHECK_STR(r.gw, "N0CALL G");
    CHECK_EQ(r.hz, 145500000);
    CHECK_EQ(r.duplex, -1);
    CHECK_EQ(r.offset_hz, 600000);
    CHECK_EQ(r.mode, RADIO_DV);
    CHECK_STR(r.group, "Club");
    CHECK_EQ(r.has_pos, 1);
    CHECK_EQ(r.lat_e6, 45000000);
    CHECK_EQ(r.lon_e6, -75000000);

    /* 8 fields, gateway from the call, module after a space, Hz */
    CHECK_EQ(line("Hotspot,w1aw c,,438012500,,,dv,Home", &r), 1);
    CHECK_STR(r.call, "W1AW   C");
    CHECK_STR(r.gw, "W1AW   G");
    CHECK_EQ(r.hz, 438012500);
    CHECK_EQ(r.duplex, 0);
    CHECK_EQ(r.offset_hz, 0);
    CHECK_EQ(r.has_pos, 0);
    CHECK_STR(r.group, "Home");

    /* FM without a call; spaces around the fields; empty position */
    CHECK_EQ(line("  Example FM , , , 146.94 , + , 0.6 , FM , ,, ", &r), 1);
    CHECK_STR(r.name, "Example FM");
    CHECK_STR(r.call, "");
    CHECK_STR(r.gw, "");
    CHECK_EQ(r.hz, 146940000);
    CHECK_EQ(r.duplex, 1);
    CHECK_EQ(r.offset_hz, 600000);
    CHECK_EQ(r.mode, RADIO_FM);
    CHECK_STR(r.group, "");
    CHECK_EQ(r.has_pos, 0);

    CHECK_EQ(line("A,W1AW   B,,1296.5,DUP-,12,DV,G,-0.5,180", &r), 1);
    CHECK_STR(r.call, "W1AW   B");
    CHECK_EQ(r.hz, 1296500000);
    CHECK_EQ(r.duplex, -1);
    CHECK_EQ(r.offset_hz, 12);          /* Hz, as written */
    CHECK_EQ(r.lat_e6, -500000);
    CHECK_EQ(r.lon_e6, 180000000);
    CHECK_EQ(line("A,N0CALL B,DIRECT,145.5,OFF,,DV,,,", &r), 1);
    CHECK_STR(r.gw, "N0CALL G");        /* DIRECT: not set, CALL's */
    CHECK_EQ(line("Sixteen chars ok,N0CALL B,,145.5,,,DV,Twelve chars", &r), 1);
    CHECK_STR(r.name, "Sixteen chars ok");
    CHECK_STR(r.group, "Twelve chars");

    /* skipped quietly */
    CHECK_EQ(line("", &r), 0);
    CHECK_EQ(line("   ", &r), 0);
    CHECK_EQ(line("# a comment", &r), 0);
    CHECK_EQ(line("  # indented", &r), 0);
    CHECK_EQ(line("NAME,CALL,GATEWAY,FREQUENCY,DUPLEX,OFFSET,MODE,GROUP,LAT,LON", &r), 0);
    CHECK_EQ(line("name,call,gateway,frequency,duplex,offset,mode,group", &r), 0);
}

static void test_bad(void)
{
    static const char *const bad[] = {
        "Example,N0CALL B,,145.5,,,DV",                         /* 7 fields */
        "Example,N0CALL B,,145.5,,,DV,G,45",                    /* 9: LAT without LON */
        "Example,N0CALL B,,145.5,,,DV,G,45,,",                  /* 11 */
        "Example,N0CALL B,,145.5,,,DV,G,45,",                   /* LON empty */
        "Example,N0CALL B,,145.5,,,DV,G,,-75",                  /* LAT empty */
        "Example,N0CALL B,,145.5,,,DV,G,91,0",                  /* past the pole */
        "Example,N0CALL B,,145.5,,,DV,G,45,181",
        "Example,N0CALL B,,145.5,,,DV,G,4x,0",
        "Example,N0CALL B,,145.5,,,DV,G,45.1234567,0",          /* 7 decimals */
        ",N0CALL B,,145.5,,,DV,G",                              /* no name */
        "Seventeen chars!!,N0CALL B,,145.5,,,DV,G",
        "Example,N0CALL B,,145.5,,,DV,Thirteen char",
        "Example,,,145.5,,,DV,G",                               /* DV without a call */
        "Example,N0CALL,,145.5,,,DV,G",                         /* no module */
        "Example,N0CALL G,,145.5,,,DV,G",                       /* R1 a gateway */
        "Example,N0CALL B,N0CALL B,145.5,,,DV,G",               /* R2 not a gateway */
        "Example,N0CALL B,W1AW G,145.5,,,DV,G",                 /* another's gateway */
        "Example,,N0CALL G,146.94,,,FM,G",                      /* R2 without R1 */
        "Example,N0CALL B,,,,,DV,G",                            /* no frequency */
        "Example,N0CALL B,,0,,,DV,G",
        "Example,N0CALL B,,145.5.1,,,DV,G",
        "Example,N0CALL B,,145.5000001,,,DV,G",
        "Example,N0CALL B,,-145.5,,,DV,G",
        "Example,N0CALL B,,99999999999,,,DV,G",                 /* 11 digits */
        "Example,N0CALL B,,5000.000000,,,DV,G",                 /* past 32 bits of Hz */
        "Example,N0CALL B,,145.5,x,,DV,G",                      /* duplex */
        "Example,N0CALL B,,145.5,-,abc,DV,G",                   /* offset */
        "Example,N0CALL B,,145.5,,,AM,G",                       /* mode */
        "Example,N0CALL B,,145.5,,,,G",
        "\"Example\",N0CALL B,,145.5,,,DV,G",                   /* quotes */
        "Example,N0CALL BB,,145.5,,,DV,G",
        "Example,N0CALL-B,,145.5,,,DV,G",
        "just some words",
        ",,,,,,,",
    };
    struct rpt r;

    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        host_checks++;
        if (line(bad[i], &r) != -1) {
            host_failed++;
            host_say_failed(__FILE__, __LINE__, "a bad line refused", bad[i]);
        }
    }
    /* a line too long */
    for (int i = 0; i < RPT_LINE_MAX + 10; i++)
        big[i] = 'A';
    big[RPT_LINE_MAX + 10] = 0;
    CHECK_EQ(line(big, &r), -1);
    /* a control character */
    CHECK_EQ(rpt_line("Ex\001,N0CALL B,,145.5,,,DV,G", 27, &r), -1);
}

static void test_file(void)
{
    struct rpt_count c;
    int n;

    /* missing, empty, only comments */
    CHECK_EQ(rpt_parse(0, list, RPT_N, &c), RPT_NOFILE);
    CHECK_EQ(c.found, 0);
    CHECK_EQ(rpt_parse("", list, RPT_N, &c), RPT_EMPTY);
    CHECK_EQ(c.found + c.bad + c.dropped, 0);
    CHECK_EQ(rpt_parse("# RPT.CSV\r\nNAME,CALL,GATEWAY,FREQUENCY,DUPLEX,OFFSET,MODE,GROUP\r\n\r\n",
                       list, RPT_N, &c), RPT_EMPTY);
    CHECK_EQ(c.bad, 0);
    /* only bad lines */
    CHECK_EQ(rpt_parse("x\ny\n", list, RPT_N, &c), RPT_EMPTY);
    CHECK_EQ(c.bad, 2);
    CHECK_EQ(c.first_bad, 1);

    /* good and bad together, CR LF, a UTF-8 mark, no last line end */
    CHECK_EQ(rpt_parse("\xEF\xBB\xBF# made-up repeaters\r\n"
                       "NAME,CALL,GATEWAY,FREQUENCY,DUPLEX,OFFSET,MODE,GROUP,LAT,LON\r\n"
                       "One,N0CALL B,,145.5,-,0.6,DV,Club,45,-75\r\n"
                       "Bad,N0CALL,,145.5,-,0.6,DV,Club\r\n"
                       "Two,W1AW C,,438.0125,,,DV,Home\r\n"
                       "Three,,,146.94,-,0.6,FM,Club",
                       list, RPT_N, &c), RPT_OK);
    CHECK_EQ(c.found, 3);
    CHECK_EQ(c.bad, 1);
    CHECK_EQ(c.first_bad, 4);
    CHECK_EQ(c.dropped, 0);
    CHECK_STR(list[0].name, "One");
    CHECK_STR(list[1].name, "Two");
    CHECK_STR(list[2].name, "Three");
    CHECK_EQ(list[2].mode, RADIO_FM);

    /* too many: RPT_N taken, the rest dropped */
    n = 0;
    for (int i = 0; i < RPT_N + 5; i++)
        n += format(big + n, (int)sizeof big - n, "R%d,N0CALL B,,%d.000000,,,DV,G\n", i, 140 + i % 10);
    CHECK(n < (int)sizeof big - 1);
    CHECK_EQ(rpt_parse(big, list, RPT_N, &c), RPT_OK);
    CHECK_EQ(c.found, RPT_N);
    CHECK_EQ(c.dropped, 5);
    CHECK_STR(list[RPT_N - 1].name, "R99");
    /* a smaller list */
    CHECK_EQ(rpt_parse(big, list, 3, &c), RPT_OK);
    CHECK_EQ(c.found, 3);
    CHECK_EQ(c.dropped, RPT_N + 2);
    /* no list: counted only */
    CHECK_EQ(rpt_parse(big, 0, 0, &c), RPT_EMPTY);
    CHECK_EQ(c.dropped, RPT_N + 5);
}

static void test_deg(void)
{
    int32_t v;

    CHECK_EQ(rpt_parse_deg("45", 2, 90, &v), 1);
    CHECK_EQ(v, 45000000);
    CHECK_EQ(rpt_parse_deg("-75.123456", 10, 180, &v), 1);
    CHECK_EQ(v, -75123456);
    CHECK_EQ(rpt_parse_deg("+0.5", 4, 90, &v), 1);
    CHECK_EQ(v, 500000);
    CHECK_EQ(rpt_parse_deg(".5", 2, 90, &v), 1);
    CHECK_EQ(v, 500000);
    CHECK_EQ(rpt_parse_deg("90", 2, 90, &v), 1);
    CHECK_EQ(rpt_parse_deg("90.000001", 9, 90, &v), 0);
    CHECK_EQ(rpt_parse_deg("-", 1, 90, &v), 0);
    CHECK_EQ(rpt_parse_deg("", 0, 90, &v), 0);
    CHECK_EQ(rpt_parse_deg("1e3", 3, 90, &v), 0);
}

static void test_near(void)
{
    struct rpt r[4];
    uint8_t order[4];
    uint32_t km[4];

    /* a degree of latitude: 111 km; of longitude at 60 N: about half */
    CHECK_EQ(rpt_km(45000000, -75000000, 46000000, -75000000), 111);
    CHECK_EQ(rpt_km(0, 0, 0, 0), 0);
    CHECK(rpt_km(60000000, 10000000, 60000000, 11000000) >= 55);
    CHECK(rpt_km(60000000, 10000000, 60000000, 11000000) <= 56);
    /* across 180 degrees: the short way */
    CHECK(rpt_km(0, 179500000, 0, -179500000) <= 112);
    CHECK(rpt_km(0, 179500000, 0, -179500000) >= 110);
    CHECK_EQ(rpt_km(90000000, 0, 90000000, 90000000), 0);      /* at the pole */

    memset(r, 0, sizeof r);
    r[0].has_pos = 1, r[0].lat_e6 = 46000000, r[0].lon_e6 = -75000000;      /* 111 km */
    r[1].has_pos = 0;                                                       /* none */
    r[2].has_pos = 1, r[2].lat_e6 = 45100000, r[2].lon_e6 = -75000000;      /* 11 km */
    r[3].has_pos = 1, r[3].lat_e6 = 45000000, r[3].lon_e6 = -76000000;      /* 79 km */
    rpt_near(r, 4, 45000000, -75000000, order, km);
    CHECK_EQ(order[0], 2);
    CHECK_EQ(order[1], 3);
    CHECK_EQ(order[2], 0);
    CHECK_EQ(order[3], 1);
    CHECK_EQ(km[2], 11);
    CHECK_EQ(km[1], 0xFFFFFFFFu);
    CHECK(km[3] >= 78 && km[3] <= 79);
    rpt_near(r, 0, 0, 0, order, 0);     /* nothing: no harm */
}

int main(void)
{
    test_good();
    test_bad();
    test_file();
    test_deg();
    test_near();
    return check_done("test_rpt");
}
