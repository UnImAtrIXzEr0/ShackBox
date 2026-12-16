/* SET > Connectors' lines: see conn.h */
#include "conn.h"
#include "lib.h"

void conn_af(char *out, int size, int route, int setting)
{
    static const char *const routes[4] = { "--", "Speaker", "BT headset", "Speaker + BT headset" };
    static const char *const settings[4] = { "AUTO", "SPK", "HEADSET", "BOTH" };

    format(out, size, "%s (%s)", routes[route >= 1 && route <= 3 ? route : 0],
           settings[setting >= 0 && setting <= 3 ? setting : 0]);
}

/* @n as "1234 B", "5.6 kB", "7.8 MB" */
static int bytes(char *out, int size, uint32_t n)
{
    if (n < 10000)
        return format(out, size, "%u B", (unsigned)n);
    if (n < 10000000)
        return format(out, size, "%u.%u kB", (unsigned)(n / 1000), (unsigned)(n / 100 % 10));
    return format(out, size, "%u.%u MB", (unsigned)(n / 1000000), (unsigned)(n / 100000 % 10));
}

void conn_traffic(char *out, int size, uint32_t in, uint32_t out_bytes)
{
    char a[16], b[16];

    bytes(a, sizeof a, in);
    bytes(b, sizeof b, out_bytes);
    format(out, size, "in %s, out %s", a, b);
}
