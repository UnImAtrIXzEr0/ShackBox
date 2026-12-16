/* Maidenhead locators and the distance between two places (maiden.c):
 * integer maths only (CORDIC), no libm. drivers/gps.c's gps_grid() goes
 * the other way (a position to its locator).
 *
 * The distance is the great circle on a sphere of 6371 km: within 0.5 %
 * of the ellipsoid's, and right at any range (rpt.c's rpt_km is flat-earth,
 * for repeaters a few tens of km away; at FT8's thousands of km it is not). */
#ifndef MAIDEN_H
#define MAIDEN_H

#include <stdint.h>

/* the middle of locator @grid (4 characters "FN31" or 6 "FN31pr", the
 * last two either case) in degrees x 10^6, north and east positive: 0, or
 * -1 not a locator */
int maiden_pos(const char *grid, int32_t *lat_e6, int32_t *lon_e6);

/* the great-circle distance in km (rounded) between two places, degrees x 10^6 */
uint32_t maiden_geo_km(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2);

/* The CORDIC underneath, for others (sun.c): angles in radians x 2^30
 * (Q30), in 64 bits.
 * The sine and cosine of @a (-pi..pi) into @s, @c (Q30). */
void maiden_sin_cos(int64_t a, int64_t *s, int64_t *c);
/* (@x, @y) turned onto the x axis, @x >= 0: its angle (-pi/2..pi/2, Q30)
 * and, if @len, its length (the units of x and y) */
int64_t maiden_to_axis(int64_t x, int64_t y, int64_t *len);

/* from locator @a's middle to @b's, km; -1 either is not a locator */
int32_t maiden_km(const char *a, const char *b);

#endif
