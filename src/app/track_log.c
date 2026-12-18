/* The GPS track logger's logic: see track_log.h */
#include "lib.h"
#include "shackbox_track.h"
#include "track_log.h"

static const uint8_t intervals[] = TRACK_INTERVALS;
#define N_IV ((int)sizeof intervals)

/* ------------------------------------------------------------ the settings */

int track_on_of(int setting)
{
    return setting == 1;
}

int track_interval_of(int setting)
{
    return setting > 0 && setting < N_IV ? intervals[setting] : 0;
}

int track_next_interval(int setting)
{
    int i = setting > 0 && setting < N_IV ? setting : 0;

    return (i + 1) % N_IV;
}

int track_gpx_of(int setting)
{
    return setting != 1;
}

/* ------------------------------------------------------------ the fix */

/* days from 1970-01-01 to a Gregorian date (the era arithmetic) */
static int32_t days_from_civil(int y, int m, int d)
{
    int era, yoe, doy, doe;

    y -= m <= 2;
    era = y / 400;                      /* y >= 2019 here: no negative years */
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

uint32_t track_unix(int year, int month, int day, int hh, int mm, int ss)
{
    static const uint8_t mdays[12] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

    if (year < 2020 || year >= 2100 || month < 1 || month > 12 || day < 1 || day > mdays[month - 1] ||
        hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 60)
        return 0;
    if (month == 2 && day == 29 && year % 4)    /* 2020..2099: every fourth a leap year */
        return 0;
    return (uint32_t)days_from_civil(year, month, day) * 86400u + (uint32_t)(hh * 3600 + mm * 60 + ss);
}

int track_fix_of(const struct track_gps *g, struct track_fix *f)
{
    uint32_t t;

    if (!g->on || !g->fix || !g->time_ok)
        return 0;
    if (!(t = track_unix(g->year, g->month, g->day, g->hh, g->mm, g->ss)))
        return 0;
    if (g->lat_e6 < -90000000 || g->lat_e6 > 90000000 || g->lon_e6 < -180000000 || g->lon_e6 > 180000000)
        return 0;
    f->t = t;
    f->lat_e7 = g->lat_e6 * 10;
    f->lon_e7 = g->lon_e6 * 10;
    f->has_alt = g->fix_type == 3;      /* a 2D fix's altitude is not measured */
    f->alt_dm = g->alt_dm;
    f->speed_cms = g->speed_cms;
    f->course_cdeg = g->course_cdeg >= 0 && g->course_cdeg < 36000 ? g->course_cdeg : -1;
    return 1;
}

/* ------------------------------------------------------------ the text */

void track_run_start(struct track_run *r, int gpx, int interval)
{
    memset(r, 0, sizeof *r);
    r->gpx = gpx ? 1 : 0;
    r->interval = interval;
    r->head = 1;
    if (interval > 0)                   /* every fix that often: any move is one */
        sbx_track_init(0, -1, 0, -1);
    else
        sbx_track_init(-1, -1, -1, -1); /* the library's: 25 m, 20 degrees, 5 min parked */
}

static int room(const struct track_run *r)
{
    return TRACK_BUF - TRACK_TAIL - r->len;
}

static void added(struct track_run *r, int n, uint32_t now_ms)
{
    if (n <= 0)
        return;
    if (!r->len)
        r->first_ms = now_ms;
    r->len = (uint16_t)(r->len + n);
    r->file_bytes += (uint32_t)n;
}

int track_run_fix(struct track_run *r, const struct track_fix *f, uint32_t now_ms)
{
    int n;

    if (!f->t || f->t == r->last_t)
        return 0;                       /* the same second again */
    if (r->interval > 0 && r->last_t && f->t > r->last_t && f->t - r->last_t < (uint32_t)r->interval)
        return 0;                       /* not yet */
    r->last_t = f->t;
    /* a long file: closed here, the next begun (one split a batch) */
    if (!r->head && !r->split && r->file_bytes >= TRACK_FILE_MAX) {
        if (track_run_end(r))
            return 0;
        r->split = (uint16_t)(r->len + 1);
    }
    if (r->head) {
        if (room(r) <= 0)
            return 0;
        if ((n = sbx_track_begin(r->gpx, 0, (uint8_t *)r->buf + r->len, room(r))) < 0) {
            r->lost++;                  /* no room for the head: tried again at the next fix */
            return 0;
        }
        if (r->split)
            r->file_bytes = 0;          /* the new file's count starts with its head */
        added(r, n, now_ms);
        r->head = 0;
    }
    n = room(r) > 0 ? sbx_track_offer(f->t, f->lat_e7, f->lon_e7, f->has_alt, f->alt_dm, f->speed_cms,
                                      f->course_cdeg, r->gpx, (uint8_t *)r->buf + r->len, room(r))
                    : -1;
    if (n == 0)
        return 0;                       /* not kept: the radio has not moved enough */
    r->points++;
    if (n < 0) {
        r->lost++;
        return 0;
    }
    added(r, n, now_ms);
    return 1;
}

int track_run_end(struct track_run *r)
{
    int n;

    if (r->head)
        return 0;                       /* no file begun */
    if ((n = sbx_track_end(r->gpx, (uint8_t *)r->buf + r->len, TRACK_BUF - r->len)) < 0)
        return -1;
    r->len = (uint16_t)(r->len + n);
    r->file_bytes += (uint32_t)n;
    r->head = 1;
    return 0;
}

int track_run_due(const struct track_run *r, uint32_t now_ms)
{
    return r->len && (r->len >= TRACK_FLUSH_AT || r->split || now_ms - r->first_ms >= TRACK_FLUSH_MS);
}

void track_run_written(struct track_run *r)
{
    r->len = 0;
    r->split = 0;
}
