/* conn.c: SET > Connectors' lines */
#include "host.h"
#include "../app/conn.c"

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static void af(void)
{
    char t[48];

    conn_af(t, sizeof t, 1, 0);
    CHECK(same(t, "Speaker (AUTO)"));
    conn_af(t, sizeof t, 2, 0);
    CHECK(same(t, "BT headset (AUTO)"));
    conn_af(t, sizeof t, 3, 3);
    CHECK(same(t, "Speaker + BT headset (BOTH)"));
    conn_af(t, sizeof t, 1, 2);         /* HEADSET asked, none there: the speaker */
    CHECK(same(t, "Speaker (HEADSET)"));
    conn_af(t, sizeof t, -1, 1);
    CHECK(same(t, "-- (SPK)"));
    conn_af(t, sizeof t, 7, 9);
    CHECK(same(t, "-- (AUTO)"));
    conn_af(t, 8, 3, 3);                /* cut short, still ended */
    CHECK(same(t, "Speaker"));
}

static void traffic(void)
{
    char t[48];

    conn_traffic(t, sizeof t, 0, 9999);
    CHECK(same(t, "in 0 B, out 9999 B"));
    conn_traffic(t, sizeof t, 10000, 123456);
    CHECK(same(t, "in 10.0 kB, out 123.4 kB"));
    conn_traffic(t, sizeof t, 9999999, 10000000);
    CHECK(same(t, "in 9999.9 kB, out 10.0 MB"));
    conn_traffic(t, sizeof t, 0xFFFFFFFFu, 12345678);
    CHECK(same(t, "in 4294.9 MB, out 12.3 MB"));
}

int main(void)
{
    af();
    traffic();
    return check_done("test_conn");
}
