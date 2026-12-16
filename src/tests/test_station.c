/* station.c: the call and the grid, taken or refused */
#include "host.h"
#include "../app/station.c"

static void test_call(void)
{
    char c[STATION_CALL_MAX + 1];

    CHECK_EQ(station_call("W1AW", c, sizeof c), 0);
    CHECK(host_same(c, "W1AW"));
    CHECK_EQ(station_call("n0call", c, sizeof c), 0);          /* case: capitals */
    CHECK(host_same(c, "N0CALL"));
    CHECK_EQ(station_call("N0CALL/P", c, sizeof c), 0);
    CHECK(host_same(c, "N0CALL/P"));
    CHECK_EQ(station_call("VE3/N0CALL", c, sizeof c), 0);
    CHECK_EQ(station_call("2E0AAA", c, sizeof c), 0);          /* a digit first */
    CHECK_EQ(station_call("AB1CDEFGHIJ", c, sizeof c), 0);     /* 11: the most */
    CHECK(host_same(c, "AB1CDEFGHIJ"));

    CHECK_EQ(station_call("AB1CDEFGHIJK", c, sizeof c), -1);   /* 12 */
    CHECK(host_same(c, ""));
    CHECK_EQ(station_call("", c, sizeof c), -1);
    CHECK_EQ(station_call("W1", c, sizeof c), -1);             /* too short */
    CHECK_EQ(station_call("NOCALL", c, sizeof c), -1);         /* no digit */
    CHECK_EQ(station_call("12345", c, sizeof c), -1);          /* no letter */
    CHECK_EQ(station_call("W1 AW", c, sizeof c), -1);          /* a space */
    CHECK_EQ(station_call("W1AW-9", c, sizeof c), -1);         /* not FT8's */
    CHECK_EQ(station_call("/W1AW", c, sizeof c), -1);
    CHECK_EQ(station_call("W1AW/", c, sizeof c), -1);
    CHECK_EQ(station_call("W1//AW", c, sizeof c), -1);
    CHECK(host_same(c, ""));
    CHECK_EQ(station_call("W1AW", c, 5), -1);                  /* no room */
}

static void test_grid(void)
{
    char g[STATION_GRID_LEN + 1];

    CHECK_EQ(station_grid("FN31", g), 0);
    CHECK(host_same(g, "FN31"));
    CHECK_EQ(station_grid("fn31", g), 0);
    CHECK(host_same(g, "FN31"));
    CHECK_EQ(station_grid("FN31pr", g), 0);                    /* six: its square */
    CHECK(host_same(g, "FN31"));
    CHECK_EQ(station_grid("AA00", g), 0);
    CHECK_EQ(station_grid("RR99", g), 0);

    CHECK_EQ(station_grid("SN31", g), -1);                     /* past R */
    CHECK(host_same(g, ""));
    CHECK_EQ(station_grid("FN3", g), -1);
    CHECK_EQ(station_grid("FN31p", g), -1);
    CHECK_EQ(station_grid("FN31py7", g), -1);
    CHECK_EQ(station_grid("F131", g), -1);
    CHECK_EQ(station_grid("FNA1", g), -1);
    CHECK_EQ(station_grid("FN31zz", g), -1);                   /* past X */
    CHECK_EQ(station_grid("", g), -1);
}

int main(void)
{
    test_call();
    test_grid();
    return check_done("test_station");
}
