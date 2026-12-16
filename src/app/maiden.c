/* Maidenhead locators and distances: see maiden.h */
#include "maiden.h"

/* angles in radians x 2^30 (Q30), in 64 bits: pi is over 2^31 */
#define PI_Q30      3373259426LL
#define HALF_PI_Q30 1686629713LL
#define CORDIC_K    652032874LL         /* 1 / the CORDIC's gain, Q30 */
#define EARTH_KM    6371

/* atan(2^-i), Q30 */
static const int32_t atan_q30[31] = {
    843314857, 497837829, 263043837, 133525159, 67021687, 33543516, 16775851, 8388437,
    4194283, 2097149, 1048576, 524288, 262144, 131072, 65536, 32768, 16384, 8192, 4096,
    2048, 1024, 512, 256, 128, 64, 32, 16, 8, 4, 2, 1,
};

/* sine and cosine of @a (Q30, -pi..pi) into @s, @c (Q30) */
static void sin_cos(int64_t a, int64_t *s, int64_t *c)
{
    int64_t x = CORDIC_K, y = 0;
    int flip = 0;

    if (a > HALF_PI_Q30) {              /* the rotation reaches 99.7 degrees: fold */
        a = PI_Q30 - a;
        flip = 1;
    } else if (a < -HALF_PI_Q30) {
        a = -PI_Q30 - a;
        flip = 1;
    }
    for (int i = 0; i < 31; i++) {
        int64_t dx = y >> i, dy = x >> i;

        if (a >= 0) {
            x -= dx;
            y += dy;
            a -= atan_q30[i];
        } else {
            x += dx;
            y -= dy;
            a += atan_q30[i];
        }
    }
    *s = y;
    *c = flip ? -x : x;
}

/* (@x, @y) turned onto the x axis, @x >= 0: its angle (Q30, -pi/2..pi/2)
 * and its length into @len (the units of x and y) */
static int64_t to_axis(int64_t x, int64_t y, int64_t *len)
{
    int64_t a = 0;

    for (int i = 0; i < 31; i++) {
        int64_t dx = y >> i, dy = x >> i;

        if (y > 0) {
            x += dx;
            y -= dy;
            a += atan_q30[i];
        } else {
            x -= dx;
            y += dy;
            a -= atan_q30[i];
        }
    }
    if (len)
        *len = x * CORDIC_K >> 30;
    return a;
}

static int64_t abs64(int64_t v)
{
    return v < 0 ? -v : v;
}

static int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

int maiden_pos(const char *g, int32_t *lat_e6, int32_t *lon_e6)
{
    int n = 0, f0, f1;
    int32_t lon, lat;

    while (n < 7 && g[n])
        n++;
    if (n != 4 && n != 6)
        return -1;
    f0 = upper(g[0]) - 'A';
    f1 = upper(g[1]) - 'A';
    if (f0 < 0 || f0 > 17 || f1 < 0 || f1 > 17 || g[2] < '0' || g[2] > '9' || g[3] < '0' || g[3] > '9')
        return -1;
    lon = f0 * 20000000 + (g[2] - '0') * 2000000 - 180000000;
    lat = f1 * 10000000 + (g[3] - '0') * 1000000 - 90000000;
    if (n == 4) {                       /* the square's middle: 2 x 1 degrees */
        lon += 1000000;
        lat += 500000;
    } else {                            /* the subsquare's: 5 x 2.5 minutes */
        int s0 = upper(g[4]) - 'A', s1 = upper(g[5]) - 'A';

        if (s0 < 0 || s0 > 23 || s1 < 0 || s1 > 23)
            return -1;
        lon += (2 * s0 + 1) * 1000000 / 24;
        lat += (2 * s1 + 1) * 1000000 / 48;
    }
    *lat_e6 = lat;
    *lon_e6 = lon;
    return 0;
}

/* a place as a unit vector, Q30 */
static void vector(int32_t lat_e6, int32_t lon_e6, int64_t v[3])
{
    int64_t sa, ca, so, co;

    /* degrees x 10^6 to Q30 radians: pi / 180 x 2^30 / 10^6 */
    sin_cos((int64_t)lat_e6 * 18740330 / 1000000, &sa, &ca);
    sin_cos((int64_t)lon_e6 * 18740330 / 1000000, &so, &co);
    v[0] = ca * co >> 30;
    v[1] = ca * so >> 30;
    v[2] = sa;
}

uint32_t maiden_geo_km(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2)
{
    int64_t a[3], b[3], cx, cy, cz, dot, xy, cross, ang;

    vector(lat1, lon1, a);
    vector(lat2, lon2, b);
    cx = (a[1] * b[2] - a[2] * b[1]) >> 30;
    cy = (a[2] * b[0] - a[0] * b[2]) >> 30;
    cz = (a[0] * b[1] - a[1] * b[0]) >> 30;
    dot = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) >> 30;
    to_axis(abs64(cx), cy, &xy);        /* |a x b|: sin of the angle between */
    to_axis(xy, cz, &cross);
    /* the angle between: atan2(sin, cos), past 90 degrees from the far side */
    ang = dot >= 0 ? to_axis(dot, cross, 0) : PI_Q30 - to_axis(-dot, cross, 0);
    if (ang < 0)
        ang = 0;
    return (uint32_t)((ang * EARTH_KM + (1LL << 29)) >> 30);
}

int32_t maiden_km(const char *a, const char *b)
{
    int32_t la, oa, lb, ob;

    if (maiden_pos(a, &la, &oa) || maiden_pos(b, &lb, &ob))
        return -1;
    return (int32_t)maiden_geo_km(la, oa, lb, ob);
}
