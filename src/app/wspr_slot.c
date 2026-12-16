/* WSPR receive's pure parts: see wspr_slot.h */
#include "wspr_slot.h"

#define MIN_MS     60000
#define UDEG       1000000              /* micro-degrees a degree */

int wspr_slot_late(int32_t utc_ms)
{
    int32_t into;

    if (utc_ms < 0)
        return -1;
    into = utc_ms % WSPR_SLOT_MS;       /* the day is 720 slots: even minutes at 0 */
    return into <= WSPR_LATE_MS ? (int)into : -1;
}

int wspr_slot_wait_s(int32_t utc_ms)
{
    if (utc_ms < 0)
        return -1;
    return (int)((WSPR_SLOT_MS - utc_ms % WSPR_SLOT_MS + 999) / 1000);
}

/* ------------------------------------------------------- 16 to 12 kHz */

/* the low-pass at 48 kHz, Q15, gain 3 (each of the three phases sums to
 * 1.0): a 48-tap Blackman-windowed sinc, cut-off 5 kHz. Made by
 *   h[k] = sinc(2 fc (k - 23.5)) * blackman(k), fc = 5000 / 48000,
 * scaled to sum 3 and rounded to 1/32768. */
static const int16_t rs_h[48] = {
    0, 2, 10, 18, 9, -35, -112, -185, -182, -26, 300, 691, 920, 708, -108, -1405,
    -2682, -3150, -2011, 1168, 6143, 11932, 17065, 20084, 20084, 17065, 11932, 6143, 1168, -2011,
    -3150, -2682, -1405, -108, 708, 920, 691, 300, -26, -182, -185, -112, -35, 9, 18, 10, 2, 0,
};

void wspr_rs_reset(struct wspr_rs *r)
{
    for (int i = 0; i < WSPR_RS_HIST; i++)
        r->x[i] = 0;
    r->e = 0;
}

int wspr_rs_put(struct wspr_rs *r, int16_t in, int16_t *out)
{
    int got = 0;

    for (int i = WSPR_RS_HIST - 1; i > 0; i--)
        r->x[i] = r->x[i - 1];
    r->x[0] = in;
    /* input i is at 3i at 48 kHz, output m at 4m: one due when this
     * input's place has reached it, e (0..2) back from here */
    if (r->e >= 0) {
        int32_t acc = 1 << 14;

        for (int q = 0; q < WSPR_RS_HIST; q++) {
            int k = 3 * q - r->e;

            if (k >= 0 && k < (int)(sizeof rs_h / sizeof rs_h[0]))
                acc += (int32_t)rs_h[k] * r->x[q];
        }
        acc >>= 15;
        *out = (int16_t)(acc > 32767 ? 32767 : acc < -32768 ? -32768 : acc);
        r->e -= 4;
        got = 1;
    }
    r->e += 3;
    return got;
}

/* --------------------------------------------------------------- spots */

static int same(const char *a, const char *b, int n)
{
    for (int i = 0; i < n; i++) {
        if (a[i] != b[i])
            return 0;
        if (!a[i])
            return 1;
    }
    return 1;
}

void wspr_spots_put(struct wspr_spots *l, struct wspr_spot *x)
{
    uint32_t oldest = l->seq > WSPR_SPOTS ? l->seq - WSPR_SPOTS : 0;

    x->heard = 1;
    for (uint32_t i = l->seq; i-- > oldest;) {     /* the newest first */
        const struct wspr_spot *o = &l->s[i % WSPR_SPOTS];

        if (o->slot_s != x->slot_s && o->dbm == x->dbm && same(o->call, x->call, sizeof x->call) &&
            same(o->grid, x->grid, sizeof x->grid)) {
            x->heard = (uint8_t)(o->heard < 255 ? o->heard + 1 : 255);
            break;
        }
    }
    l->s[l->seq % WSPR_SPOTS] = *x;
    l->seq++;
}

int wspr_spots_get(const struct wspr_spots *l, uint32_t i, struct wspr_spot *out)
{
    if (i >= l->seq || l->seq - i > WSPR_SPOTS)
        return -1;
    *out = l->s[i % WSPR_SPOTS];
    return 0;
}

/* ------------------------------------------------- distance and bearing */

/* sin of each whole degree 0..90, 65536 = 1 */
static const int32_t sin_q16[91] = {
    0, 1144, 2287, 3430, 4572, 5712, 6850, 7987, 9121, 10252, 11380, 12505, 13626, 14742, 15855,
    16962, 18064, 19161, 20252, 21336, 22415, 23486, 24550, 25607, 26656, 27697, 28729, 29753, 30767,
    31772, 32768, 33754, 34729, 35693, 36647, 37590, 38521, 39441, 40348, 41243, 42126, 42995, 43852,
    44695, 45525, 46341, 47143, 47930, 48703, 49461, 50203, 50931, 51643, 52339, 53020, 53684, 54332,
    54963, 55578, 56175, 56756, 57319, 57865, 58393, 58903, 59396, 59870, 60326, 60764, 61183, 61584,
    61966, 62328, 62672, 62997, 63303, 63589, 63856, 64104, 64332, 64540, 64729, 64898, 65048, 65177,
    65287, 65376, 65446, 65496, 65526, 65536,
};

/* atan(2^-i) in micro-degrees, for CORDIC */
static const int32_t atan_udeg[28] = {
    45000000, 26565051, 14036243, 7125016, 3576334, 1789911, 895174, 447614, 223811, 111906,
    55953, 27976, 13988, 6994, 3497, 1749, 874, 437, 219, 109, 55, 27, 14, 7, 3, 2, 1, 0,
};

/* sin over 0..90 degrees, between the table's degrees in a straight line */
static int32_t sin_quarter(int32_t a)
{
    int32_t i = a / UDEG, f = a % UDEG;

    if (i >= 90)
        return sin_q16[90];
    return sin_q16[i] + (int32_t)((int64_t)(sin_q16[i + 1] - sin_q16[i]) * f / UDEG);
}

/* sin of @a micro-degrees, 65536 = 1 */
static int32_t isin(int32_t a)
{
    a %= 360 * UDEG;
    if (a < 0)
        a += 360 * UDEG;
    if (a <= 90 * UDEG)
        return sin_quarter(a);
    if (a <= 180 * UDEG)
        return sin_quarter(180 * UDEG - a);
    if (a <= 270 * UDEG)
        return -sin_quarter(a - 180 * UDEG);
    return -sin_quarter(360 * UDEG - a);
}

static int32_t icos(int32_t a)
{
    return isin(a % (360 * UDEG) + 90 * UDEG);
}

static int64_t abs64(int64_t v)
{
    return v < 0 ? -v : v;
}

/* the angle of (x, y), micro-degrees, -180..180 (CORDIC, vectoring) */
static int32_t iatan2(int64_t y, int64_t x)
{
    int32_t a = 0;

    if (!x && !y)
        return 0;
    while (abs64(x) < ((int64_t)1 << 40) && abs64(y) < ((int64_t)1 << 40)) {     /* bits for the shifts */
        x *= 2;
        y *= 2;
    }
    while (abs64(x) >= ((int64_t)1 << 50) || abs64(y) >= ((int64_t)1 << 50)) {
        x /= 2;
        y /= 2;
    }
    if (x < 0) {                        /* into the right half: a quarter turn */
        int64_t t = x;

        if (y >= 0) {
            x = y, y = -t, a = 90 * UDEG;
        } else {
            x = -y, y = t, a = -90 * UDEG;
        }
    }
    for (int i = 0; i < 28; i++) {
        int64_t nx;

        if (y > 0) {
            nx = x + (y >> i);
            y -= x >> i;
            a += atan_udeg[i];
        } else {
            nx = x - (y >> i);
            y += x >> i;
            a -= atan_udeg[i];
        }
        x = nx;
    }
    return a;
}

static uint64_t isqrt64(uint64_t v)
{
    uint64_t r = 0, b = (uint64_t)1 << 62;

    while (b > v)
        b >>= 2;
    while (b) {
        if (v >= r + b) {
            v -= r + b;
            r = (r >> 1) + b;
        } else {
            r >>= 1;
        }
        b >>= 2;
    }
    return r;
}

static int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

int wspr_grid_pos(const char *g, int32_t *lat_udeg, int32_t *lon_udeg)
{
    int f0, f1, s0, s1;
    int32_t lat, lon;

    f0 = upper(g[0]) - 'A';
    if (f0 < 0 || f0 > 17)
        return -1;
    f1 = upper(g[1]) - 'A';
    if (f1 < 0 || f1 > 17 || g[2] < '0' || g[2] > '9' || g[3] < '0' || g[3] > '9')
        return -1;
    lon = -180 * UDEG + f0 * 20 * UDEG + (g[2] - '0') * 2 * UDEG;
    lat = -90 * UDEG + f1 * 10 * UDEG + (g[3] - '0') * UDEG;
    if (!g[4]) {                        /* the square's middle */
        lon += UDEG;
        lat += UDEG / 2;
    } else {
        s0 = upper(g[4]) - 'A';
        if (s0 < 0 || s0 > 23)
            return -1;
        s1 = upper(g[5]) - 'A';
        if (s1 < 0 || s1 > 23)
            return -1;
        lon += (s0 * 2 + 1) * UDEG / 24;  /* 5' by 2.5', its middle */
        lat += (s1 * 2 + 1) * UDEG / 48;
    }
    *lat_udeg = lat;
    *lon_udeg = lon;
    return 0;
}

int wspr_path(const char *from, const char *to, int32_t *km, int *deg)
{
    int32_t p1, l1, p2, l2, sp1, cp1, sp2, cp2, dl, sdl, cdl;
    int64_t v1[3], v2[3], c[3], dot, y, x;
    int32_t ang, br;

    if (wspr_grid_pos(from, &p1, &l1) || wspr_grid_pos(to, &p2, &l2))
        return -1;
    sp1 = isin(p1), cp1 = icos(p1), sp2 = isin(p2), cp2 = icos(p2);
    /* unit vectors (65536 = 1); the angle between them from their cross
     * and dot products */
    v1[0] = (int64_t)cp1 * icos(l1) >> 16, v1[1] = (int64_t)cp1 * isin(l1) >> 16, v1[2] = sp1;
    v2[0] = (int64_t)cp2 * icos(l2) >> 16, v2[1] = (int64_t)cp2 * isin(l2) >> 16, v2[2] = sp2;
    c[0] = (v1[1] * v2[2] - v1[2] * v2[1]) >> 16;
    c[1] = (v1[2] * v2[0] - v1[0] * v2[2]) >> 16;
    c[2] = (v1[0] * v2[1] - v1[1] * v2[0]) >> 16;
    dot = (v1[0] * v2[0] + v1[1] * v2[1] + v1[2] * v2[2]) >> 16;
    ang = iatan2((int64_t)isqrt64((uint64_t)(c[0] * c[0] + c[1] * c[1] + c[2] * c[2])), dot);
    /* 6371 km: 111.19493 km a degree */
    *km = (int32_t)(((int64_t)ang * 111195 + 500000000) / 1000000000);
    /* the initial bearing */
    dl = l2 - l1;
    sdl = isin(dl), cdl = icos(dl);
    y = (int64_t)sdl * cp2;
    x = (int64_t)cp1 * sp2 - (((int64_t)sp1 * cp2) >> 16) * cdl;
    br = iatan2(y, x);
    if (br < 0)
        br += 360 * UDEG;
    *deg = (int)((br + UDEG / 2) / UDEG) % 360;
    return 0;
}

int wspr_spot_hz(const struct wspr_spot *x)
{
    return (int)((x->freq_dhz + 22 + 5) / 10);      /* + 2.2 Hz: the middle; + 0.5 rounds */
}

int wspr_recent(uint32_t slot_s, int32_t utc_ms)
{
    uint32_t day = 86400000u, age;

    if (utc_ms < 0 || slot_s >= 86400u)
        return 0;
    age = ((uint32_t)utc_ms + day - slot_s * 1000u) % day;
    return age < 3u * WSPR_SLOT_MS;
}
