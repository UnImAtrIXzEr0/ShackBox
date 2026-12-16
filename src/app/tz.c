/* The automatic UTC offset: see tz.h */
#include "lib.h"
#include "tz.h"

/* the rules, from the IANA tz database's Rule lines in force from 2026 */
const struct tz_rule tz_rules[TZ_RULES] = {
    [TZ_NONE]    = { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 }, 0 },
    [TZ_US]      = { { 3, 8, 0, TZ_WALL, 120 }, { 11, 1, 0, TZ_WALL, 120 }, 0 },
    [TZ_EU]      = { { 3, 0, 0, TZ_UTC, 60 }, { 10, 0, 0, TZ_UTC, 60 }, 0 },
    [TZ_AU]      = { { 10, 1, 0, TZ_STD, 120 }, { 4, 1, 0, TZ_STD, 120 }, 0 },
    [TZ_NZ]      = { { 9, 0, 0, TZ_STD, 120 }, { 4, 1, 0, TZ_STD, 120 }, 0 },
    [TZ_CHATHAM] = { { 9, 0, 0, TZ_STD, 165 }, { 4, 1, 0, TZ_STD, 165 }, 0 },
    [TZ_CHILE]   = { { 9, 2, 0, TZ_UTC, 240 }, { 4, 2, 0, TZ_UTC, 180 }, 0 },
    [TZ_CUBA]    = { { 3, 8, 0, TZ_STD, 0 }, { 11, 1, 0, TZ_STD, 0 }, 2026 },
    [TZ_ISRAEL]  = { { 3, 23, 5, TZ_WALL, 120 }, { 10, 0, 0, TZ_WALL, 120 }, 0 },
    [TZ_LEBANON] = { { 3, 0, 0, TZ_WALL, 0 }, { 10, 0, 0, TZ_WALL, 0 }, 0 },
    [TZ_EGYPT]   = { { 4, 0, 5, TZ_WALL, 0 }, { 10, 0, 4, TZ_WALL, 1440 }, 0 },
};

/* floor(a / b), b > 0 */
static int32_t div_floor(int32_t a, int32_t b)
{
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

int tz_find(int32_t lat_e6, int32_t lon_e6)
{
    int32_t lat = div_floor(lat_e6, 10000), lon = div_floor(lon_e6, 10000);

    for (int i = 0; i < tz_boxes_n; i++) {
        const struct tz_box *b = &tz_boxes[i];

        if (lat >= b->lat0 && lat < b->lat1 && lon >= b->lon0 && lon < b->lon1)
            return b->zone;
    }
    return -1;
}

int tz_nautical_q(int32_t lon_e6)
{
    int h = (lon_e6 + (lon_e6 < 0 ? -7500000 : 7500000)) / 15000000;

    return (h < -12 ? -12 : h > 12 ? 12 : h) * 4;
}

int32_t tz_days(int y, int mo, int d)
{
    int32_t era, yoe, doy, doe;

    y -= mo <= 2;
    era = div_floor(y, 400);
    yoe = y - era * 400;
    doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

/* 0 Sunday .. 6 Saturday; 1970-01-01 was a Thursday */
static int weekday(int32_t days)
{
    return (int)((days % 7 + 11) % 7);
}

/* @c in year @y as UTC minutes from 1970; @wall_q the wall clock's offset
 * then (standard, or standard + DST), quarter hours */
static int32_t change_utc(const struct tz_change *c, int y, int std_q, int wall_q)
{
    int32_t day;

    if (c->day) {                       /* the first dow on or after day */
        day = tz_days(y, c->month, c->day);
        day += (c->dow - weekday(day) + 7) % 7;
    } else {                            /* the last dow of the month */
        day = (c->month == 12 ? tz_days(y + 1, 1, 1) : tz_days(y, c->month + 1, 1)) - 1;
        day -= (weekday(day) - c->dow + 7) % 7;
    }
    return day * 1440 + c->min - (c->basis == TZ_UTC ? 0 : c->basis == TZ_STD ? std_q * 15 : wall_q * 15);
}

int tz_dst(int rule, int std_q, int y, int mo, int d, int hh, int mm)
{
    const struct tz_rule *r;
    int32_t t, on, off;

    if (rule <= TZ_NONE || rule >= TZ_RULES)
        return 0;
    r = &tz_rules[rule];
    t = tz_days(y, mo, d) * 1440 + hh * 60 + mm;
    on = change_utc(&r->on, y, std_q, std_q);           /* before it: standard time */
    off = change_utc(&r->off, y, std_q, std_q + 4);     /* before it: DST */
    if (r->stay && y == r->stay)        /* DST from its start to the end of the year */
        return t >= on;
    if (r->stay && y == r->stay + 1)    /* ... and on until its end */
        return t < off;
    if (on < off)                       /* the north: DST inside the year */
        return t >= on && t < off;
    return t >= on || t < off;          /* the south: DST over the new year */
}

static int32_t distance(int32_t a, int32_t b)
{
    return a > b ? a - b : b - a;
}

void tz_auto_step(struct tz_auto *a, const struct tz_now *n)
{
    int std, rule;

    if (n->fix && (!a->have || n->now_ms - a->at_ms >= TZ_RECHECK_MS ||
                   distance(n->lat_e6, a->lat_e6) >= TZ_MOVED_E6 ||
                   distance(n->lon_e6, a->lon_e6) >= TZ_MOVED_E6)) {
        int zone = tz_find(n->lat_e6, n->lon_e6);
        int naut = tz_nautical_q(n->lon_e6);

        if (!a->have || zone != a->zone || (zone < 0 && naut != a->nautical_q))
            a->dst = 0;                 /* a new zone: no DST known until its time */
        a->zone = zone;
        a->nautical_q = naut;
        a->lat_e6 = n->lat_e6;
        a->lon_e6 = n->lon_e6;
        a->at_ms = n->now_ms;
        a->have = 1;
    }
    if (!a->have)
        return;
    std = a->zone >= 0 ? tz_zones[a->zone].std_q : a->nautical_q;
    rule = a->zone >= 0 ? tz_zones[a->zone].rule : TZ_NONE;
    if (n->time_ok)
        a->dst = tz_dst(rule, std, n->y, n->mo, n->d, n->hh, n->mm);
    a->offset_q = std + (a->dst ? 4 : 0);
}

int tz_use_q(const struct tz_auto *a, int auto_on, int manual_q)
{
    return auto_on && a->have ? a->offset_q : manual_q;
}

void tz_text(char *out, int size, const struct tz_auto *a)
{
    if (!a->have)
        format(out, size, "waiting for a GPS fix");
    else if (a->zone < 0)
        format(out, size, "Sea UTC%c%d (approx.)", a->nautical_q < 0 ? '-' : '+',
               (a->nautical_q < 0 ? -a->nautical_q : a->nautical_q) / 4);
    else
        format(out, size, "%s%s", tz_zones[a->zone].name, a->dst ? " DST" : "");
}

void tz_offset_text(char *out, int size, int q)
{
    int m = q < 0 ? -q * 15 : q * 15;

    format(out, size, "UTC%c%02d:%02d", q < 0 ? '-' : '+', m / 60, m % 60);
}
