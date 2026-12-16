/* Where the sun is (sun.c), for the world map's day, night and gray line:
 * the subsolar point (the place the sun is overhead) from the UTC date
 * and time, and the sun's elevation seen from any place. Integer maths
 * only (maiden.c's CORDIC), no libm, no FPU.
 *
 * The equations are those of NOAA's Solar Calculator (Global Monitoring
 * Laboratory, "NOAA Solar Calculations" spreadsheet, after Meeus'
 * Astronomical Algorithms; a US government work, public domain): the
 * sun's mean longitude and anomaly, the equation of the centre, the
 * apparent longitude, the obliquity, the declination and the equation
 * of time. Their error is about a hundredth of a degree in the
 * declination and a few seconds of time (a quarter of a degree of
 * longitude is a minute), far finer than the map's degree a pixel.
 * No refraction. */
#ifndef SUN_H
#define SUN_H

#include <stdint.h>

struct sun_pos {
    int32_t lat_e6, lon_e6;             /* the subsolar point, degrees x 10^6, north and east positive */
    int32_t eqt_s;                      /* the equation of time, seconds (apparent less mean solar time) */
};

/* the day of the year (1 on 1 January), or 0 for a date that is not one
 * (years 2000..2099 only: the GPS's two digits) */
int sun_day_of_year(int year, int month, int day);

/* the subsolar point at @sec (seconds of the UTC day, 0..86399) on the
 * UTC date @year-@month-@day: 0, or -1 for a date or time not taken */
int sun_subsolar(int year, int month, int day, int32_t sec, struct sun_pos *out);

/* the sine of the sun's elevation at a place (degrees x 10^6), Q30:
 * 2^30 overhead, 0 on the horizon, below it negative */
int32_t sun_sin_elev(const struct sun_pos *s, int32_t lat_e6, int32_t lon_e6);
/* ... and the elevation itself, hundredths of a degree (-9000..9000) */
int sun_elev_cd(const struct sun_pos *s, int32_t lat_e6, int32_t lon_e6);

/* day, the gray line (civil twilight, the sun 0..6 degrees down),
 * nautical twilight (6..12 down) and night, from the sine of the
 * elevation (Q30) */
enum { SUN_DAY, SUN_CIVIL, SUN_NAUTICAL, SUN_NIGHT };
int sun_level(int32_t sin_elev_q30);

#endif
