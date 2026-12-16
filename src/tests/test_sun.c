/* sun.c: the subsolar point against published equinoxes, solstices and
 * equations of time, and the elevation seen from places on the globe */
#include "host.h"
#include "../app/maiden.c"
#include "../app/sun.c"

/* @got within @tol of @want */
static int near(long long got, long long want, long long tol)
{
    return got >= want - tol && got <= want + tol;
}

/* the subsolar point at a UTC date and time */
static struct sun_pos at(int y, int mo, int d, int h, int mi)
{
    struct sun_pos s = { 0, 0, 0 };

    CHECK_EQ(sun_subsolar(y, mo, d, h * 3600 + mi * 60, &s), 0);
    return s;
}

int main(void)
{
    struct sun_pos s;

    /* the days of the year, leap years */
    CHECK_EQ(sun_day_of_year(2025, 1, 1), 1);
    CHECK_EQ(sun_day_of_year(2025, 3, 1), 60);
    CHECK_EQ(sun_day_of_year(2024, 3, 1), 61);
    CHECK_EQ(sun_day_of_year(2024, 12, 31), 366);
    CHECK_EQ(sun_day_of_year(2025, 12, 31), 365);
    CHECK_EQ(sun_day_of_year(2000, 2, 29), 60);         /* 2000: a leap year */
    /* not dates */
    CHECK_EQ(sun_day_of_year(2025, 2, 29), 0);
    CHECK_EQ(sun_day_of_year(2025, 13, 1), 0);
    CHECK_EQ(sun_day_of_year(2025, 0, 1), 0);
    CHECK_EQ(sun_day_of_year(2025, 4, 31), 0);
    CHECK_EQ(sun_day_of_year(2025, 4, 0), 0);
    CHECK_EQ(sun_day_of_year(1999, 4, 1), 0);
    CHECK_EQ(sun_subsolar(2025, 2, 30, 0, &s), -1);
    CHECK_EQ(sun_subsolar(2025, 2, 3, 86400, &s), -1);
    CHECK_EQ(sun_subsolar(2025, 2, 3, -1, &s), -1);

    /* the equinoxes and solstices of 2024 (UTC, to the minute): the
     * declination 0 and +-23.44 degrees, within a degree (it is within
     * a few hundredths: 0.05) */
    s = at(2024, 3, 20, 3, 6);
    CHECK(near(s.lat_e6, 0, 1000000));
    CHECK(near(s.lat_e6, 0, 50000));
    s = at(2024, 6, 20, 20, 51);
    CHECK(near(s.lat_e6, 23440000, 1000000));
    CHECK(near(s.lat_e6, 23440000, 50000));
    /* then the equation of time is -1.6 minutes: noon at 132.3 W */
    CHECK(near(s.lon_e6, -132300000, 1000000));
    s = at(2024, 9, 22, 12, 44);
    CHECK(near(s.lat_e6, 0, 1000000));
    CHECK(near(s.lat_e6, 0, 50000));
    s = at(2024, 12, 21, 9, 21);
    CHECK(near(s.lat_e6, -23440000, 1000000));
    CHECK(near(s.lat_e6, -23440000, 50000));

    /* the equation of time's extremes: +16.4 min early in November, -14.2
     * min mid-February; at 12:00 UTC noon is at -16.4 / 4 = 4.1 W and
     * 14.2 / 4 = 3.55 E. Near zero mid-April: noon on Greenwich. */
    s = at(2025, 11, 3, 12, 0);
    CHECK(near(s.eqt_s, 16 * 60 + 24, 30));
    CHECK(near(s.lon_e6, -4100000, 300000));
    CHECK(near(s.lat_e6, -15000000, 1000000));    /* early November: about 15 S */
    s = at(2025, 2, 11, 12, 0);
    CHECK(near(s.eqt_s, -(14 * 60 + 12), 30));
    CHECK(near(s.lon_e6, 3550000, 300000));
    s = at(2025, 4, 15, 12, 0);
    CHECK(near(s.lon_e6, 0, 300000));
    /* midnight UTC: noon on the date line, kept within -180..180 */
    s = at(2025, 4, 15, 0, 0);
    CHECK(near(s.lon_e6 < 0 ? s.lon_e6 + 360000000 : s.lon_e6, 180000000, 300000));
    CHECK(s.lon_e6 > -180000000 && s.lon_e6 <= 180000000);
    /* 18:00 UTC: 90 W */
    s = at(2025, 4, 15, 18, 0);
    CHECK(near(s.lon_e6, -90000000, 300000));

    /* the elevation: overhead at the subsolar point, -90 at its far side,
     * on the horizon 90 degrees away, the declination at the pole */
    s.lat_e6 = 0;
    s.lon_e6 = 0;
    CHECK(near(sun_elev_cd(&s, 0, 0), 9000, 2));
    CHECK(near(sun_elev_cd(&s, 0, 180000000), -9000, 2));
    CHECK(near(sun_elev_cd(&s, 0, 90000000), 0, 2));
    CHECK(near(sun_elev_cd(&s, 0, -90000000), 0, 2));
    CHECK(near(sun_elev_cd(&s, 30000000, 0), 6000, 2));
    CHECK(near(sun_elev_cd(&s, 0, 120000000), -3000, 2));
    s.lat_e6 = 23440000;
    s.lon_e6 = -132300000;
    CHECK(near(sun_elev_cd(&s, 90000000, 0), 2344, 2));
    CHECK(near(sun_elev_cd(&s, -90000000, 0), -2344, 2));
    CHECK(near(sun_elev_cd(&s, 23440000, -132300000), 9000, 2));
    /* the sine: 2^30 overhead, 0.5 at 30 degrees */
    s.lat_e6 = 0;
    s.lon_e6 = 0;
    CHECK(near(sun_sin_elev(&s, 0, 0), 1 << 30, 4096));
    CHECK(near(sun_sin_elev(&s, 60000000, 0), 1 << 29, 4096));
    CHECK(near(sun_sin_elev(&s, 0, 180000000), -(1 << 30), 4096));

    /* the levels: day, the gray line to 6 below, nautical to 12, night */
    CHECK_EQ(sun_level(1 << 30), SUN_DAY);
    CHECK_EQ(sun_level(0), SUN_DAY);
    CHECK_EQ(sun_level(-1), SUN_CIVIL);
    CHECK_EQ(sun_level(sun_sin_elev(&s, 0, 95000000)), SUN_CIVIL);       /* 5 down */
    CHECK_EQ(sun_level(sun_sin_elev(&s, 0, 97000000)), SUN_NAUTICAL);    /* 7 down */
    CHECK_EQ(sun_level(sun_sin_elev(&s, 0, 101000000)), SUN_NAUTICAL);   /* 11 down */
    CHECK_EQ(sun_level(sun_sin_elev(&s, 0, 103000000)), SUN_NIGHT);      /* 13 down */
    CHECK_EQ(sun_level(-(1 << 30)), SUN_NIGHT);

    return check_done("test_sun");
}
