/* The automatic UTC offset (SET > Time Set > UTC Offset Mode: Auto (GPS)):
 * the time zone from the GPS position, by a coarse table of rectangles
 * (tz_tab.c, made by tools/mktz.py; docs/PROVENANCE.md, "Time zones"),
 * and its daylight saving by the zone's rule for the UTC date and time.
 * Where no rectangle holds the position (the open sea), the nautical
 * offset, round(lon / 15) hours, shown as approximate.
 *
 * The position is used here and nowhere else: it is not kept past the
 * last lookup (struct tz_auto, RAM only), not saved, not logged and not
 * sent. Made apart from LVGL and the tasks so the host tests check it;
 * tz_clock.c joins it to the GPS and the settings. */
#ifndef TZ_H
#define TZ_H

#include <stdint.h>

/* daylight saving rules, as the IANA tz database has them for 2026 on */
enum {
    TZ_NONE,        /* no DST */
    TZ_US,          /* US, Canada: Mar Sun>=8 2:00 wall, Nov Sun>=1 2:00 wall */
    TZ_EU,          /* EU, UK, Moldova: Mar lastSun 1:00u, Oct lastSun 1:00u */
    TZ_AU,          /* NSW, Vic, Tas, SA, Norfolk: Oct Sun>=1 2:00s, Apr Sun>=1 2:00s (3:00 DST) */
    TZ_NZ,          /* NZ: Sep lastSun 2:00s, Apr Sun>=1 2:00s (3:00 DST) */
    TZ_CHATHAM,     /* Chatham: as NZ, at 2:45s */
    TZ_CHILE,       /* Chile, Easter Island: Sep Sun>=2 4:00u, Apr Sun>=2 3:00u */
    TZ_CUBA,        /* Cuba: Mar Sun>=8 0:00s, Nov Sun>=1 0:00s; no change from March 2026 to November 2027 */
    TZ_ISRAEL,      /* Israel: Mar Fri>=23 2:00 wall, Oct lastSun 2:00 wall */
    TZ_LEBANON,     /* Lebanon: Mar lastSun 0:00 wall, Oct lastSun 0:00 wall */
    TZ_EGYPT,       /* Egypt: Apr lastFri 0:00 wall, Oct lastThu 24:00 wall */
    TZ_RULES
};

/* a change, as a tz database Rule line: in @month, the first @dow (0
 * Sunday) on or after day @day, or with @day 0 the last @dow; at @min
 * minutes after midnight of the local wall clock, local standard time or
 * UTC */
enum { TZ_WALL, TZ_STD, TZ_UTC };
struct tz_change {
    uint8_t month, day, dow, basis;
    uint16_t min;
};
struct tz_rule {
    struct tz_change on, off;           /* DST starts, ends; an hour's saving */
    int16_t stay;                       /* a year DST does not end, nor start the next (Cuba 2026); 0 none */
};
extern const struct tz_rule tz_rules[TZ_RULES];

struct tz_zone {
    const char *name;                   /* the IANA name, "America/New_York" */
    int8_t std_q;                       /* standard time's offset, quarter hours */
    uint8_t rule;                       /* TZ_* */
};
/* [lat0, lat1) x [lon0, lon1), hundredths of a degree */
struct tz_box {
    int16_t lat0, lat1, lon0, lon1;
    uint8_t zone;                       /* tz_zones[] index */
};
extern const struct tz_zone tz_zones[];
extern const int tz_zones_n;
extern const struct tz_box tz_boxes[];
extern const int tz_boxes_n;

/* the zone at a position (degrees x 10^6, north and east positive): its
 * tz_zones[] index; -1 none (the sea, a place the table has not) */
int tz_find(int32_t lat_e6, int32_t lon_e6);
/* the nautical offset, round(lon / 15) hours, in quarter hours (-48..48) */
int tz_nautical_q(int32_t lon_e6);
/* days from 1970-01-01 to a date */
int32_t tz_days(int y, int mo, int d);
/* 1: @rule, with standard offset @std_q quarter hours, is on DST at
 * UTC y-mo-d hh:mm */
int tz_dst(int rule, int std_q, int y, int mo, int d, int hh, int mm);

/* the automatic offset's state; all 0 at the start: nothing picked */
struct tz_now {
    int fix;                            /* a position (the GPS's fix) */
    int32_t lat_e6, lon_e6;
    int time_ok;                        /* the UTC date and time below are current */
    int y, mo, d, hh, mm;
    uint32_t now_ms;                    /* a clock in ms, for the hourly check */
};
struct tz_auto {
    int have;                           /* a zone was picked, from a fix */
    int zone;                           /* tz_zones[] index; -1 the nautical offset */
    int nautical_q;                     /* ... then that */
    int32_t lat_e6, lon_e6;             /* where the last lookup was (RAM only) */
    uint32_t at_ms;                     /* when */
    int offset_q, dst;                  /* the offset now, and 1 on DST */
};
#define TZ_RECHECK_MS 3600000u          /* the zone looked up again hourly with a fix */
#define TZ_MOVED_E6   100000            /* ... and when the position moved 0.1 degree (about 11 km) */

/* one step with what the GPS has: the zone looked up on the first fix,
 * hourly and after a move; the offset worked out from the zone and the
 * UTC time (so DST changes at its minute). Without a fix the zone picked
 * last is kept; without a time, the offset worked out last. */
void tz_auto_step(struct tz_auto *a, const struct tz_now *n);
/* the offset to use, quarter hours: @manual_q unless @auto_on and a zone
 * was picked */
int tz_use_q(const struct tz_auto *a, int auto_on, int manual_q);
/* what it picked, for the screen: "America/New_York DST",
 * "America/Phoenix", "Sea UTC-5 (approx.)", "waiting for a GPS fix" */
void tz_text(char *out, int size, const struct tz_auto *a);
/* the offset as "UTC-05:00" */
void tz_offset_text(char *out, int size, int q);

#endif
