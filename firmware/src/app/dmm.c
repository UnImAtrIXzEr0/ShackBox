/* The DMM bridge's poll, figures, alarm and log: see dmm.h */
#define LOG_TAG "dmm"
#include "FreeRTOS.h"
#include "task.h"
#include "dmm.h"
#include "errors.h"
#include "fat.h"
#include "gps.h"
#include "heap_room.h"
#include "lib.h"
#include "log.h"
#include "recfile.h"
#include "remote.h"
#include "tcp_client.h"
#include "timeset.h"
#include "wifi.h"
#include "sd_paths.h"

#define JOB_MS      1500                /* an exchange with the bridge, at most */
#define GRACE_MS    2000                /* ... and this long for the Wi-Fi task to end it */
#define FRESH_MS    1000                /* an answer this young: the trend's and the log's */
#define RETRY_MS    2000                /* the heap refused: asked again after this */
#define LOG_BUF     1024                /* the rows waiting for the card */
#define TEXT_ROOM   (DMM_FILE_MAX + 512)    /* fat_load reads whole sectors; the NUL after */
#define DATE        0x5D90              /* 2026-12-16: a file's date when the GPS has none */

struct dmm {
    struct dmm_status st;               /* under the critical section */
    struct dmm_trend trend;             /* under the critical section */
    /* the remote task's own */
    struct dmm_cfg cfg;
    uint32_t ticket;                    /* the exchange under way (tcp_client.h), 0 none */
    uint32_t ask_ms, job_ms, good_ms, row_ms, flush_ms;
    uint32_t last_seq;
    int have_seq;
    uint32_t reset_seen, reload_seen;
    uint32_t dir;                       /* \IC-705\DMM's first cluster, 0 not yet */
    char buf_name[13];                  /* the file the buffer's rows are for */
    char checked[13];                   /* the file known to be there (its header written) */
    int buf_n;
    char buf[LOG_BUF];
};

static struct dmm *L;
/* the gui task's asks; the alarm kept while nothing polls (small) */
static volatile int want_page, want_log, no_mem;
static volatile uint32_t reset_req, reload_req;
static struct dmm_alarm alarm;          /* under the critical section */

static uint32_t now_ms(void)
{
    return xTaskGetTickCount() * portTICK_PERIOD_MS;
}

/* ------------------------------------------------------------ the gui task */

void dmm_page(int open)
{
    want_page = open;
    if (open)
        reload_req++;                   /* DMM.TXT as it is now */
}

void dmm_get(struct dmm_status *s)
{
    taskENTER_CRITICAL();
    if (L)
        *s = L->st;
    else
        memset(s, 0, sizeof *s);
    s->no_mem = !L && no_mem;
    s->al = alarm;
    taskEXIT_CRITICAL();
}

int dmm_trend(int64_t *out, int max, int *fam)
{
    int n = 0;

    *fam = DMM_FAM_NONE;
    taskENTER_CRITICAL();
    if (L) {
        n = dmm_trend_get(&L->trend, out, max);
        *fam = L->trend.fam;
    }
    taskEXIT_CRITICAL();
    return n;
}

void dmm_set_log(int on)
{
    want_log = on;
}

void dmm_reset(void)
{
    reset_req++;
}

void dmm_reload(void)
{
    reload_req++;
}

void dmm_set_alarm(int on)
{
    taskENTER_CRITICAL();
    alarm.on = (uint8_t)!!on;
    alarm.state = DMM_AL_IN;            /* a reading already out rings again */
    taskEXIT_CRITICAL();
}

void dmm_set_limit(int hi, int have, int64_t nano, int fam)
{
    taskENTER_CRITICAL();
    if (alarm.fam != fam) {             /* another quantity: the other limit means nothing */
        alarm.fam = (uint8_t)fam;
        alarm.have_hi = alarm.have_lo = 0;
    }
    if (hi) {
        alarm.have_hi = (uint8_t)!!have;
        alarm.hi = nano;
    } else {
        alarm.have_lo = (uint8_t)!!have;
        alarm.lo = nano;
    }
    alarm.state = DMM_AL_IN;
    taskEXIT_CRITICAL();
}

uint32_t dmm_alarm_rings(char *a, char *b)
{
    uint32_t n = 0;

    a[0] = b[0] = 0;
    taskENTER_CRITICAL();
    if (L) {
        n = L->st.alarm_events;
        memcpy(a, L->st.alarm_text[0], sizeof L->st.alarm_text[0]);
        memcpy(b, L->st.alarm_text[1], sizeof L->st.alarm_text[1]);
    }
    taskEXIT_CRITICAL();
    return n;
}

/* ------------------------------------------------------------ the remote task */

static void changed(struct dmm *l)
{
    l->st.seq++;
}

/* DMM.TXT into l->cfg (the defaults if there is none) */
static void load_cfg(struct dmm *l)
{
    struct dmm_cfg c;
    uint32_t dir, cluster, size;
    char *text;
    int bad = 0, found = -1, r;

    dmm_cfg_default(&c);
    if (ic705_dir && !sdp_file_dir(SDF_DMM_CFG, &dir) && !(r = fat_find_in(dir, DMM_FILE, 0, &cluster, &size))) {
        if (size > DMM_FILE_MAX || !heap_room(TEXT_ROOM) || !(text = pvPortMalloc(TEXT_ROOM))) {
            LOGW("%s: %lu bytes, too big (or no memory): the defaults", DMM_FILE, (unsigned long)size);
            bad = 1;
        } else {
            if (size && fat_load(cluster, size, (uint8_t *)text, TEXT_ROOM)) {
                LOGW("%s: not read: the defaults", DMM_FILE);
                bad = 1;
            } else {
                text[size] = 0;
                dmm_cfg_parse(text, &c, &bad);
                found = 1;
            }
            vPortFree(text);
        }
    }
    l->cfg = c;
    LOGI("bridge %s:%u (%s%s)", c.host, (unsigned)c.port, found > 0 ? DMM_FILE : "the default",
         bad ? ", lines skipped" : "");
    taskENTER_CRITICAL();
    memcpy(l->st.host, c.host, sizeof l->st.host);
    l->st.port = c.port;
    l->st.cfg = found;
    l->st.cfg_bad = bad;
    changed(l);
    taskEXIT_CRITICAL();
}

static struct dmm *start(uint32_t now)
{
    static uint32_t tried;
    struct dmm *l;

    if (no_mem && now - tried < RETRY_MS)
        return 0;
    tried = now;
    if (!heap_room(sizeof *l) || !(l = pvPortMalloc(sizeof *l))) {
        if (!no_mem)
            LOGE("no memory (%u bytes)", (unsigned)sizeof *l);
        no_mem = 1;
        return 0;
    }
    memset(l, 0, sizeof *l);
    l->st.on = 1;
    dmm_stats_reset(&l->st.st);
    dmm_trend_reset(&l->trend);
    l->ask_ms = now - DMM_POLL_MS;
    l->reset_seen = reset_req;
    l->reload_seen = reload_req;
    load_cfg(l);
    __asm__ volatile("" ::: "memory");  /* all in place before the gui task sees it */
    taskENTER_CRITICAL();
    L = l;
    no_mem = 0;
    taskEXIT_CRITICAL();
    LOGI("polling: %u bytes; heap free %u", (unsigned)sizeof *l, (unsigned)xPortGetFreeHeapSize());
    return l;
}

/* a FAT date and time from the GPS, or DATE */
static void stamp(uint16_t *date, uint16_t *time)
{
    if (timeset_ok(&gps, now_ms()) && gps.year >= 2020 && gps.year < 2100) {
        *date = rec_fat_date(gps.year, gps.month, gps.day);
        *time = rec_fat_time(gps.hh, gps.mm, gps.ss);
    } else {
        *date = DATE;
        *time = 0;
    }
}

static void log_note(struct dmm *l, const char *name, int r)
{
    taskENTER_CRITICAL();
    format(l->st.log_note, sizeof l->st.log_note, "%s: %s", name, error_name(r));
    changed(l);
    taskEXIT_CRITICAL();
}

/* the buffer's rows to the card: 0, or after a failure the log off */
static int flush(struct dmm *l, uint32_t now)
{
    uint16_t date, time;
    uint32_t cluster, size;
    int r = 0;

    l->flush_ms = now;
    if (!l->buf_n)
        return 0;
    stamp(&date, &time);
    if (!ic705_dir)
        r = E_NOCARD;
    else if (!l->dir && (r = sdp_write_dir(SDP_DMM, date, time, &l->dir)))
        l->dir = 0;
    if (!r && strcmp(l->checked, l->buf_name)) {
        r = fat_find_in(l->dir, l->buf_name, 0, &cluster, &size);
        if (r == E_NOFILE || (!r && !size))     /* new: its header first */
            r = fat_append(l->dir, l->buf_name, (const uint8_t *)DMM_CSV_HEAD, sizeof DMM_CSV_HEAD - 1,
                           date, time);
        if (!r)
            memcpy(l->checked, l->buf_name, sizeof l->checked);
    }
    if (!r)
        r = fat_append(l->dir, l->buf_name, (const uint8_t *)l->buf, (uint32_t)l->buf_n, date, time);
    l->buf_n = 0;
    taskENTER_CRITICAL();
    if (!r)
        l->st.log_rows += l->st.log_waiting;
    l->st.log_waiting = 0;
    changed(l);
    taskEXIT_CRITICAL();
    if (r) {
        char path[32];

        sdp_path(SDP_DMM, SDP_AT_WRITE, path, sizeof path);
        LOGW("%s\\%s: %s; the log stopped", path, l->buf_name, error_name(r));
        log_note(l, l->buf_name, r);
        want_log = 0;
        taskENTER_CRITICAL();
        l->st.log_on = 0;
        taskEXIT_CRITICAL();
    }
    return r;
}

/* a row a second of the latest reading, to the card every DMM_FLUSH_MS */
static void logging(struct dmm *l, uint32_t now)
{
    char row[DMM_LINE_MAX + 48], utc[24], name[13];
    int n;

    if (!want_log) {
        if (l->st.log_on) {
            flush(l, now);
            taskENTER_CRITICAL();
            l->st.log_on = 0;
            changed(l);
            taskEXIT_CRITICAL();
            LOGI("log off: %lu rows", (unsigned long)l->st.log_rows);
        }
        return;
    }
    if (!l->st.log_on) {
        taskENTER_CRITICAL();
        l->st.log_on = 1;
        l->st.log_rows = l->st.log_waiting = 0;
        l->st.log_note[0] = 0;
        changed(l);
        taskEXIT_CRITICAL();
        l->row_ms = now - DMM_LOG_EVERY_MS;
        l->flush_ms = now;
        LOGI("log on");
    }
    if (now - l->row_ms >= DMM_LOG_EVERY_MS && l->st.have && l->st.r.ok && now - l->good_ms < FRESH_MS) {
        if (timeset_ok(&gps, now)) {
            dmm_csv_name(name, gps.year, gps.month, gps.day);
            format(utc, sizeof utc, "%04d-%02d-%02dT%02d:%02d:%02dZ", gps.year, gps.month, gps.day, gps.hh,
                   gps.mm, gps.ss);
        } else {
            dmm_csv_name(name, 0, 0, 0);
            utc[0] = 0;
        }
        if ((n = dmm_csv_row(row, sizeof row, utc, now / 1000, &l->st.r)) > 0) {
            if (l->buf_n && (strcmp(name, l->buf_name) || l->buf_n + n > LOG_BUF) && flush(l, now))
                return;
            memcpy(l->buf_name, name, sizeof l->buf_name);
            memcpy(l->buf + l->buf_n, row, (unsigned)n);
            l->buf_n += n;
            taskENTER_CRITICAL();
            l->st.log_waiting++;
            memcpy(l->st.log_name, name, sizeof l->st.log_name);
            changed(l);
            taskEXIT_CRITICAL();
        }
        l->row_ms = now;
    }
    if (l->buf_n && now - l->flush_ms >= DMM_FLUSH_MS)
        flush(l, now);
}

/* a good line from the bridge */
static void good(struct dmm *l, const struct dmm_reading *r, uint32_t now)
{
    int fresh = !l->have_seq || r->seq != l->last_seq, ev = 0, fam = dmm_family(r->unit);
    struct dmm_alarm a;

    memset(&a, 0, sizeof a);
    l->have_seq = 1;
    l->last_seq = r->seq;
    l->good_ms = now;
    taskENTER_CRITICAL();
    l->st.r = *r;
    l->st.have = 1;
    l->st.err[0] = 0;
    l->st.answers++;
    if (fresh && r->ok) {
        if (!r->ol)
            dmm_stats_put(&l->st.st, fam, r->nano);
        ev = dmm_alarm_check(&alarm, fam, r->nano, r->ol);
        a = alarm;
    }
    changed(l);
    taskEXIT_CRITICAL();
    if (ev) {
        char v[24], lim[24], t[2][48];

        if (r->ol)
            format(v, sizeof v, "OL");
        else
            dmm_show(v, sizeof v, r->nano, fam);
        dmm_show(lim, sizeof lim, ev == DMM_AL_HIGH ? a.hi : a.lo, fam);
        format(t[0], sizeof t[0], "DMM %s: %s", ev == DMM_AL_HIGH ? "HIGH" : "LOW", v);
        format(t[1], sizeof t[1], "%s the %s limit, %s", ev == DMM_AL_HIGH ? "over" : "under",
               ev == DMM_AL_HIGH ? "high" : "low", lim);
        LOGW("alarm: %s, %s", t[0], t[1]);
        taskENTER_CRITICAL();
        memcpy(l->st.alarm_text, t, sizeof t);
        l->st.alarm_events++;
        changed(l);
        taskEXIT_CRITICAL();
    }
}

/* the exchange's end */
static void answered(struct dmm *l, enum tcp_client_state s, const uint8_t *in, int n, uint32_t now)
{
    struct dmm_reading r;
    const char *why;
    int e = 0;

    if (s == TCPC_DONE && !(e = dmm_parse((const char *)in, n, &r))) {
        good(l, &r, now);
        return;
    }
    why = s == TCPC_DONE ? dmm_err_name(e) : tcp_client_name(s);
    taskENTER_CRITICAL();
    format(l->st.err, sizeof l->st.err, "%s", why);
    l->st.failures++;
    changed(l);
    taskEXIT_CRITICAL();
}

/* the bridge asked every DMM_POLL_MS, its answers taken */
static void exchange(struct dmm *l, uint32_t now)
{
    struct tcp_client_job j;
    int64_t point;
    int wifi_on, wifi;

    if (l->ticket) {
        uint8_t in[TCP_CLIENT_IN_MAX];
        int n = 0, err = 0;
        enum tcp_client_state s = tcp_client_result(l->ticket, in, sizeof in, &n, &err);

        if (s == TCPC_RUNNING) {
            if (now - l->job_ms < JOB_MS + GRACE_MS)
                return;
            tcp_client_cancel(l->ticket);       /* the Wi-Fi task never got to it */
            s = TCPC_TIMEOUT;
        }
        l->ticket = 0;
        answered(l, s, in, n, now);
        return;
    }
    if (now - l->ask_ms < DMM_POLL_MS)
        return;
    l->ask_ms = now;
    /* the trend: the last answer, if it is fresh and a value */
    point = l->st.have && l->st.r.ok && !l->st.r.ol && now - l->good_ms < FRESH_MS ? l->st.r.nano : DMM_GAP;
    wifi = wifi_address(&wifi_on) != 0;
    taskENTER_CRITICAL();
    dmm_trend_put(&l->trend, dmm_family(l->st.r.unit), point);
    l->st.wifi = wifi;
    if (!wifi)
        format(l->st.err, sizeof l->st.err, "%s", wifi_on ? "Wi-Fi not connected" : "Wi-Fi off");
    changed(l);
    taskEXIT_CRITICAL();
    if (!wifi)
        return;
    memset(&j, 0, sizeof j);
    j.host = l->cfg.host;
    j.ip = l->cfg.ip;
    j.port = l->cfg.port;
    j.out = "R\n";
    j.out_n = 2;
    j.stop_n = TCP_CLIENT_IN_MAX;       /* a line is DMM_LINE_MAX at most */
    j.stop_lf = 1;
    j.timeout_ms = JOB_MS;
    l->ticket = tcp_client_start(&j);   /* 0: HOME's turn; asked again at the next poll */
    l->job_ms = now;
    if (l->ticket) {
        taskENTER_CRITICAL();
        l->st.polls++;
        taskEXIT_CRITICAL();
    }
}

static void stop(struct dmm *l)
{
    if (l->ticket)
        tcp_client_cancel(l->ticket);
    if (l->st.log_on)
        flush(l, now_ms());
    taskENTER_CRITICAL();
    L = 0;
    taskEXIT_CRITICAL();
    LOGI("stopped: %lu polls, %lu answers, %lu failed", (unsigned long)l->st.polls,
         (unsigned long)l->st.answers, (unsigned long)l->st.failures);
    vPortFree(l);
}

void dmm_poll(void)
{
    struct dmm *l = L;
    uint32_t now = now_ms();

    if (!want_page && !want_log && !alarm.on) {
        if (l)
            stop(l);
        return;
    }
    if (!l && !(l = start(now)))
        return;
    if (l->reload_seen != reload_req) {
        l->reload_seen = reload_req;
        load_cfg(l);
    }
    if (l->reset_seen != reset_req) {
        l->reset_seen = reset_req;
        taskENTER_CRITICAL();
        dmm_stats_reset(&l->st.st);
        changed(l);
        taskEXIT_CRITICAL();
    }
    exchange(l, now);
    logging(l, now);
    taskENTER_CRITICAL();
    l->st.age_ms = l->st.have ? now - l->good_ms : 0;
    taskEXIT_CRITICAL();
}
