/* The GPS track logger's card side: see track_card.h */
#include "FreeRTOS.h"
#include "task.h"
#include "errors.h"
#include "fat.h"
#include "gps.h"
#include "lib.h"
#include "log.h"
#include "page_mem.h"
#include "recfile.h"
#include "remote.h"
#include "sd.h"
#include "settings.h"
#include "shackbox_track.h"
#include "track_card.h"
#include "track_log.h"

#undef LOG_TAG
#define LOG_TAG "track"
#define DATE   0x5B87                   /* 2025-12-07: a file's date without the GPS's (as rec.c) */
#define LBA_N  512                      /* clusters looked at for a file's end: TRACK_FILE_MAX at 2 KB */

/* the heap's, while ON */
struct track_mem {
    struct track_run run;
    char name[13];                      /* the file now; "" none */
    uint8_t new_file;                   /* the next text written starts a file */
    uint32_t dir;                       /* its folder */
};

/* the remote task's own */
static struct track_mem *m;
static struct {
    uint32_t at_ms;                     /* when the setting was last read */
    int read;                           /* read once */
    int on, gpx, interval;
    int refused;                        /* no room for this ON: not asked again until OFF */
    uint32_t rmc_ms;                    /* the last fix's RMC, offered */
} c;
static volatile int polling;            /* track_card_flush waits it out */

/* shared: under a critical section */
static struct track_status st;

static void status_set(int state)
{
    taskENTER_CRITICAL();
    st.state = state;
    if (m) {
        memcpy(st.name, m->name, sizeof st.name);
        st.points = m->run.points;
        st.waiting = m->run.len;
        st.gpx = m->run.gpx;
        st.interval = m->run.interval;
    }
    taskEXIT_CRITICAL();
}

void track_status(struct track_status *s)
{
    taskENTER_CRITICAL();
    *s = st;
    taskEXIT_CRITICAL();
}

/* the GPS's date and time if it has them, else DATE */
static void stamp(uint16_t *date, uint16_t *time)
{
    if (gps.time_ok && gps.year >= 2020 && gps.year < 2100) {
        *date = rec_fat_date(gps.year, gps.month, gps.day);
        *time = rec_fat_time(gps.hh, gps.mm, gps.ss);
    } else {
        *date = DATE;
        *time = 0;
    }
}

/* ------------------------------------------------------------ the names */

/* "TRK0042.GPX": 42 and *@gpx 1; "TRK0042.CSV": 42, 0; -1 not one of ours */
static int number_of(const char *name, int *gpx)
{
    int n = 0;

    for (int i = 0; i < 3; i++)
        if ((name[i] & ~0x20) != "TRK"[i])
            return -1;
    for (int i = 3; i < 7; i++) {
        if (name[i] < '0' || name[i] > '9')
            return -1;
        n = n * 10 + name[i] - '0';
    }
    if (name[7] != '.' || name[11])
        return -1;
    if ((name[8] & ~0x20) == 'G' && (name[9] & ~0x20) == 'P' && (name[10] & ~0x20) == 'X')
        *gpx = 1;
    else if ((name[8] & ~0x20) == 'C' && (name[9] & ~0x20) == 'S' && (name[10] & ~0x20) == 'V')
        *gpx = 0;
    else
        return -1;
    return n;
}

struct newest {
    int top;                            /* the highest number; 0 none */
    int gpx;                            /* its kind */
    char name[13];
};

static void look(const char *name, uint32_t size, int is_dir, void *arg)
{
    struct newest *w = arg;
    int gpx = 0, n = is_dir ? -1 : number_of(name, &gpx);

    (void)size;
    if (n > w->top || (n == w->top && n > 0 && gpx)) {
        w->top = n;
        w->gpx = gpx;
        memcpy(w->name, name, sizeof w->name);
    }
}

/* ------------------------------------------------------------ a file left open */

/* the last @n (<= 16) bytes of a file into @out: 0, or an E_ code;
 * E_TOOBIG if its end is past the clusters looked at */
static int tail(uint32_t cluster, uint32_t size, uint8_t *out, int n, uint32_t *lba, uint8_t *sec)
{
    uint32_t spc, from = size - (uint32_t)n;
    int k;

    if ((k = fat_map(cluster, size, lba, LBA_N, &spc)) < 0)
        return k;
    for (int i = 0; i < n; i++) {
        uint32_t o = from + (uint32_t)i, ci = o / (512u * spc);
        int r;

        if (ci >= (uint32_t)k || ci >= LBA_N)
            return E_TOOBIG;
        if (i == 0 || o % 512 == 0)
            if ((r = sd_read(lba[ci] + o / 512 % spc, 1, sec)))
                return r;
        out[i] = sec[o % 512];
    }
    return 0;
}

/* the newest track file, if it is a GPX file a power cut left open, gets
 * its closing tags */
static void close_left_open(void)
{
    static const char end[] = "</gpx>";
    struct newest w;
    uint32_t dir, cluster, size, *lba;
    uint8_t t[16], *sec;
    uint16_t date, time;
    int r, n, i;
    char e[TRACK_TAIL];

    memset(&w, 0, sizeof w);
    if (sdp_each(SDP_TRACK, look, &w) || !w.top || !w.gpx)
        return;
    if (sdp_find(SDP_TRACK, w.name, &dir, &cluster, &size) || size < sizeof t)
        return;
    if (!(lba = page_mem_take(LBA_N * sizeof *lba + 512, "GPS track check")))
        return;                         /* left as it is: most programs read it */
    sec = (uint8_t *)(lba + LBA_N);
    r = tail(cluster, size, t, sizeof t, lba, sec);
    vPortFree(lba);
    if (r) {
        LOGW("%s: its end not read (%s)", w.name, error_name(r));
        return;
    }
    for (i = (int)sizeof t; i > 0 && (t[i - 1] == '\n' || t[i - 1] == '\r' || t[i - 1] == ' '); i--)
        ;
    if (i >= (int)sizeof end - 1 && !memcmp(t + i - (sizeof end - 1), end, sizeof end - 1))
        return;                         /* closed */
    if ((n = sbx_track_end(1, (uint8_t *)e, sizeof e)) <= 0)
        return;
    stamp(&date, &time);
    r = fat_done(fat_append(dir, w.name, (const uint8_t *)e, (uint32_t)n, date, time));
    if (r)
        LOGW("%s left open, not closed (%s)", w.name, error_name(r));
    else
        LOGI("%s was left open (power cut?): closed", w.name);
}

/* ------------------------------------------------------------ writing */

/* a new file's name (the next number in either folder) into m->name and
 * its folder m->dir */
static int name_new(void)
{
    struct newest w;
    uint16_t date, time;
    int r;

    stamp(&date, &time);
    if ((r = sdp_write_dir(SDP_TRACK, date, time, &m->dir)))
        return r;
    memset(&w, 0, sizeof w);
    if ((r = sdp_each(SDP_TRACK, look, &w)))
        return r;
    if (w.top >= 9999)
        return E_DIRFULL;
    format(m->name, sizeof m->name, "TRK%04d.%s", w.top + 1, m->run.gpx ? "GPX" : "CSV");
    return 0;
}

/* @n bytes of text to the file, a new one first if one starts here */
static int put(const char *t, int n)
{
    uint16_t date, time;
    int r;

    if (n <= 0)
        return 0;
    if (!ic705_dir)
        return E_NOCARD;
    if (m->new_file || !m->name[0]) {
        if ((r = name_new())) {
            m->name[0] = 0;
            return r;
        }
        m->new_file = 0;
        LOGI("track to %s", m->name);
    }
    stamp(&date, &time);
    return fat_done(fat_append(m->dir, m->name, (const uint8_t *)t, (uint32_t)n, date, time));
}

/* what waits, to the card */
static void write_out(void)
{
    struct track_run *r = &m->run;
    int split = r->split, e, e1 = 0, fresh = m->new_file || !m->name[0];

    if (split) {                        /* a file closed at split - 1, the next from there */
        e1 = put(r->buf, split - 1);
        m->new_file = 1;
        fresh = 1;
        e = put(r->buf + split - 1, r->len - (split - 1));
    } else {
        e = put(r->buf, r->len);
    }
    if (e && fresh && !r->head)
        r->head = 1;                    /* the new file's head was in what was lost: again */
    if (e || e1) {
        r->lost++;
        LOGW("track text not written (%s)", error_name(e ? e : e1));
    }
    taskENTER_CRITICAL();
    st.error = e ? e : e1;
    st.lost = r->lost;
    taskEXIT_CRITICAL();
    track_run_written(r);
}

/* ------------------------------------------------------------ the run */

static void begin(void)
{
    close_left_open();                  /* before the first file of the run */
    track_run_start(&m->run, c.gpx, c.interval);
    m->name[0] = 0;
    m->new_file = 1;
    c.rmc_ms = gps.rmc_ms;              /* from the next fix on */
    LOGI("on: %s, %s", c.gpx ? "GPX" : "CSV", c.interval ? "every few seconds" : "Auto");
}

/* the file closed, what waits written */
static void end_run(void)
{
    if (track_run_end(&m->run))
        LOGW("closing tags not added");
    if (m->run.len)
        write_out();
}

static void stop(void)
{
    end_run();
    LOGI("off: %u points", (unsigned)m->run.points);
    vPortFree(m);
    m = 0;
    taskENTER_CRITICAL();
    memset(&st, 0, sizeof st);
    taskEXIT_CRITICAL();
}

static void read_setting(uint32_t now_ms)
{
    struct settings s;

    if (c.read && now_ms - c.at_ms < TRACK_SETTING_MS)
        return;
    c.read = 1;
    c.at_ms = now_ms;
    settings_get(&s);
    c.on = track_on_of(s.track_on);
    c.gpx = track_gpx_of(s.track_fmt);
    c.interval = track_interval_of(s.track_iv);
    if (!c.on)
        c.refused = 0;
}

/* the GPS's fields, together */
static void gps_now(struct track_gps *g)
{
    taskENTER_CRITICAL();
    g->on = gps.on;
    g->fix = gps.fix;
    g->time_ok = gps.time_ok;
    g->fix_type = gps.fix_type;
    g->lat_e6 = gps.lat_e6;
    g->lon_e6 = gps.lon_e6;
    g->alt_dm = gps.alt_dm;
    g->speed_cms = gps.speed_cms;
    g->course_cdeg = gps.course_cdeg;
    g->year = gps.year;
    g->month = gps.month;
    g->day = gps.day;
    g->hh = gps.hh;
    g->mm = gps.mm;
    g->ss = gps.ss;
    taskEXIT_CRITICAL();
}

void track_card_poll(uint32_t now_ms)
{
    struct track_gps g;
    struct track_fix f;
    int state;

    polling = 1;
    read_setting(now_ms);
    if (!c.on) {
        if (m)
            stop();
        polling = 0;
        return;
    }
    if (!m) {
        if (c.refused || !ic705_dir) {
            status_set(c.refused ? TRACK_NO_ROOM : TRACK_NO_CARD);
            polling = 0;
            return;
        }
        if (!(m = page_mem_take(sizeof *m, "GPS track"))) {
            c.refused = 1;
            LOGW("no room for the track (%u bytes): OFF and ON again to retry", (unsigned)sizeof(struct track_mem));
            status_set(TRACK_NO_ROOM);
            polling = 0;
            return;
        }
        memset(m, 0, sizeof *m);
        begin();
    } else if (c.gpx != m->run.gpx || c.interval != m->run.interval) {
        end_run();                      /* Interval or Format changed: a new file */
        begin();
    }
    gps_now(&g);
    if (!g.on) {
        state = TRACK_GPS_OFF;
    } else if (gps.rmc_ms == c.rmc_ms) {    /* no new fix since the last poll: as it was */
        state = st.state == TRACK_LOGGING ? TRACK_LOGGING : TRACK_NO_FIX;
    } else {
        c.rmc_ms = gps.rmc_ms;
        if (track_fix_of(&g, &f)) {
            track_run_fix(&m->run, &f, now_ms);
            state = TRACK_LOGGING;
        } else {
            state = TRACK_NO_FIX;
        }
    }
    if (!ic705_dir)
        state = TRACK_NO_CARD;
    if (track_run_due(&m->run, now_ms))
        write_out();
    status_set(state);
    polling = 0;
}

void track_card_flush(void)
{
    if (!m || polling)
        return;
    end_run();
}
