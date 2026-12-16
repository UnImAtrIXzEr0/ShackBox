/* Where the sun is: see sun.h */
#include "sun.h"
#include "maiden.h"

#define PI_Q30      3373259426LL
#define TWO_PI_Q30  6746518852LL
#define DEG_E6_Q30  18740330LL          /* pi / 180 x 2^30, for degrees x 10^6 / 10^6 */
#define SIN6_Q30    112236583           /* sin 6 degrees */
#define SIN12_Q30   223243478           /* sin 12 degrees */

static int leap(int year)
{
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

int sun_day_of_year(int year, int month, int day)
{
    static const uint8_t days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int n = 0;

    if (year < 2000 || year > 2099 || month < 1 || month > 12 || day < 1)
        return 0;
    if (day > days[month - 1] + (month == 2 && leap(year)))
        return 0;
    for (int m = 1; m < month; m++)
        n += days[m - 1] + (m == 2 && leap(year));
    return n + day;
}

/* @a (Q30) into -pi..pi */
static int64_t wrap(int64_t a)
{
    a %= TWO_PI_Q30;
    if (a > PI_Q30)
        a -= TWO_PI_Q30;
    else if (a < -PI_Q30)
        a += TWO_PI_Q30;
    return a;
}

static void sc(int64_t a, int64_t *s, int64_t *c)
{
    maiden_sin_cos(wrap(a), s, c);
}

/* degrees x 10^6 into (-180, 180] */
static int32_t wrap_lon(int64_t lon)
{
    lon %= 360000000;
    if (lon > 180000000)
        lon -= 360000000;
    else if (lon <= -180000000)
        lon += 360000000;
    return (int32_t)lon;
}

/* days from 1 January 2000 to @year-@month-@day (a date sun_day_of_year takes) */
static int32_t days_2000(int year, int month, int day)
{
    int32_t n = 0;

    for (int y = 2000; y < year; y++)
        n += leap(y) ? 366 : 365;
    return n + sun_day_of_year(year, month, day) - 1;
}

/* degrees x 10^6 to radians, Q30, -pi..pi */
static int64_t rad(int64_t deg_e6)
{
    return wrap(deg_e6 % 360000000 * DEG_E6_Q30 / 1000000);
}

int sun_subsolar(int year, int month, int day, int32_t sec, struct sun_pos *out)
{
    int64_t t, l0, m, sm, cm, s2m, c2m, s3m, c3m, c, om, so, co, lam, eps, sl, cl, se, ce, len, decl;
    int64_t s2l, c2l, s4l, c4l, e, y, eqt;

    if (!sun_day_of_year(year, month, day) || sec < 0 || sec >= 86400)
        return -1;
    /* seconds from J2000.0 (1 January 2000, 12:00); T, in Julian
     * centuries, is t / 3155760000. UTC for the time scale: the minute or
     * so between them moves the sun 1/1440 of a degree. */
    t = (int64_t)days_2000(year, month, day) * 86400 + sec - 43200;
    /* the geometric mean longitude and the mean anomaly, degrees x 10^6
     * (their T^2 terms are under 0.0003 degrees this century) */
    l0 = 280466460 + t * 98564736 / 8640000;
    m = 357529110 + t * 98560028 / 8640000;
    sc(rad(m), &sm, &cm);
    sc(rad(2 * (m % 360000000)), &s2m, &c2m);
    sc(rad(3 * (m % 360000000)), &s3m, &c3m);
    /* the equation of the centre */
    c = (1914602 * sm - 4817 * t / 3155760 * sm / 1000 + 19993 * s2m + 289 * s3m) >> 30;
    /* the apparent longitude: the nutation and the aberration */
    om = 125040000 - t * 193413600 / 315576000;
    sc(rad(om), &so, &co);
    lam = l0 + c - 5690 - (4780 * so >> 30);
    /* the obliquity of the ecliptic, corrected */
    eps = 23439291 - 13004 * t / 3155760000 + (2560 * co >> 30);
    sc(rad(lam), &sl, &cl);
    sc(rad(eps), &se, &ce);
    /* the declination, asin(sin eps sin lam): the angle of
     * (|(cos lam, cos eps sin lam)|, sin eps sin lam) */
    maiden_to_axis(cl < 0 ? -cl : cl, ce * sl >> 30, &len);
    decl = maiden_to_axis(len, se * sl >> 30, 0);
    out->lat_e6 = (int32_t)(decl * 1000000 / DEG_E6_Q30);
    /* the equation of time, radians (Q30), y = tan^2(eps / 2):
     * y sin 2L0 - 2e sin M + 4ey sin M cos 2L0 - y^2/2 sin 4L0 - 5/4 e^2 sin 2M */
    e = (16708634LL << 30) / 1000000000 - (42037LL << 30) / 1000000000 * t / 3155760000;
    y = (((1LL << 30) - ce) << 30) / ((1LL << 30) + ce);
    sc(rad(2 * (l0 % 360000000)), &s2l, &c2l);
    sc(rad(4 * (l0 % 360000000)), &s4l, &c4l);
    eqt = (y * s2l >> 30) - (2 * e * sm >> 30) + ((((4 * e * y >> 30) * sm) >> 30) * c2l >> 30)
          - ((y * y >> 30) * s4l >> 31) - ((((5 * e * e >> 30) * s2m) >> 30) >> 2);
    /* in minutes x 10^6: 4 minutes a degree */
    eqt = eqt * 4 * 1000000 / DEG_E6_Q30;
    out->eqt_s = (int32_t)(eqt * 60 / 1000000);
    /* noon where the true solar time is 12:00: 4 minutes a degree east */
    out->lon_e6 = wrap_lon(-((int64_t)sec * 1000000 / 240 - 180000000 + eqt / 4));
    return 0;
}

/* a place as a unit vector, Q30 */
static void unit_vec(int32_t lat_e6, int32_t lon_e6, int64_t v[3])
{
    int64_t sa, ca, so, co;

    sc((int64_t)lat_e6 * DEG_E6_Q30 / 1000000, &sa, &ca);
    sc((int64_t)lon_e6 * DEG_E6_Q30 / 1000000, &so, &co);
    v[0] = ca * co >> 30;
    v[1] = ca * so >> 30;
    v[2] = sa;
}

int32_t sun_sin_elev(const struct sun_pos *s, int32_t lat_e6, int32_t lon_e6)
{
    int64_t p[3], u[3], d;

    unit_vec(lat_e6, lon_e6, p);
    unit_vec(s->lat_e6, s->lon_e6, u);
    d = (p[0] * u[0] + p[1] * u[1] + p[2] * u[2]) >> 30;
    return (int32_t)(d > (1LL << 30) ? 1LL << 30 : d < -(1LL << 30) ? -(1LL << 30) : d);
}

int sun_elev_cd(const struct sun_pos *s, int32_t lat_e6, int32_t lon_e6)
{
    int64_t p[3], u[3], cx, cy, cz, xy, cross, dot, a;

    unit_vec(lat_e6, lon_e6, p);
    unit_vec(s->lat_e6, s->lon_e6, u);
    cx = (p[1] * u[2] - p[2] * u[1]) >> 30;
    cy = (p[2] * u[0] - p[0] * u[2]) >> 30;
    cz = (p[0] * u[1] - p[1] * u[0]) >> 30;
    dot = (p[0] * u[0] + p[1] * u[1] + p[2] * u[2]) >> 30;
    maiden_to_axis(cx < 0 ? -cx : cx, cy, &xy);
    maiden_to_axis(xy, cz, &cross);     /* |p x u|: the cosine of the elevation */
    /* the elevation is the angle of (cos, sin) */
    a = maiden_to_axis(cross, dot, 0);
    return (int)((a * 18000 + (a < 0 ? -PI_Q30 / 2 : PI_Q30 / 2)) / PI_Q30);
}

int sun_level(int32_t s)
{
    return s >= 0 ? SUN_DAY : s >= -SIN6_Q30 ? SUN_CIVIL : s >= -SIN12_Q30 ? SUN_NAUTICAL : SUN_NIGHT;
}
