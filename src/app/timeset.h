/* SET > Time Set's lines (timeset.c): the clock is the GPS's time, there
 * is no clock chip of its own, so the date and time shown are the GNSS
 * receiver's (drivers/gps.h), with the UTC offset for the local time.
 * Made apart from LVGL so the host tests check them. */
#ifndef TIMESET_H
#define TIMESET_H

#include <stdint.h>
#include "gps.h"

#define TIMESET_STALE_MS 3000           /* the time not heard for that long: unknown (gps_utc_minutes) */

/* 1: @g's time is current at @now (ms, the GPS task's clock) */
int timeset_ok(const struct gps_state *g, uint32_t now);
/* the UTC date "2026-12-15", the UTC time "12:34:56", the local time with
 * @offset_q quarter hours "07:34:56", with " -1d" / " +1d" when its date
 * is not UTC's; "--" when the time is not current */
void timeset_date(char *out, int size, const struct gps_state *g, uint32_t now);
void timeset_utc(char *out, int size, const struct gps_state *g, uint32_t now);
void timeset_local(char *out, int size, const struct gps_state *g, uint32_t now, int offset_q);
/* where the clock is: "GPS off", "waiting for the GPS", "lost 12 s ago",
 * "from the GPS" */
void timeset_sync(char *out, int size, const struct gps_state *g, uint32_t now);

#endif
