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

/* from locator @a's middle to @b's, km; -1 either is not a locator */
int32_t maiden_km(const char *a, const char *b);

#endif
